// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Alexandre and contributors. See LICENSE and NOTICE.
//! The ghost port: HTTPS (HTTP/1.1) for the bytes of time-trial ghosts, beside the lobby.
//!
//! The game moves a ghost outside gRPC: Ugcstore hands it a link, and its own HTTP client (libcurl, HTTP/1.1, HTTPS
//! only) sends a `PUT` there or a `GET` (research/docs/GHOSTS-1.8.0.md, section 4). The links are this server's
//! (`mkwmp_rules::records`): `https://<name>:<port>/ugc/<up|dl>/<token>`. The mod sends every name the game looks up to
//! the lobby's address and keeps a port other than 443, and it checks the certificate against the lobby's CA: so the
//! name is one the lobby's certificate covers (the tenant's, by default) and the port is this one.
//!
//! Settings (environment):
//! - `MKWMP_UGC_PORT`: the port, TCP (default 8908; 0 = no ghost port, and no ghost uploads or downloads);
//! - `MKWMP_UGC_HOST`: the name the links carry (default `t-e96531c6-lp1.lp1.t.npln.srv.nintendo.net`).

use std::path::{Path, PathBuf};
use std::sync::Arc;
use std::time::{Duration, SystemTime, UNIX_EPOCH};

use mkwmp_rules::records::{Records, MAX_GHOST};
use rustls_pki_types::pem::PemObject;
use rustls_pki_types::{CertificateDer, PrivateKeyDer};
use tokio::io::{AsyncRead, AsyncReadExt, AsyncWrite, AsyncWriteExt};
use tokio::net::TcpListener;
use tokio_rustls::TlsAcceptor;

pub const DEFAULT_PORT: u16 = 8908;
/// The name the game itself reaches the lobby by (the tenant's), which every lobby certificate covers.
pub const DEFAULT_HOST: &str = "t-e96531c6-lp1.lp1.t.npln.srv.nintendo.net";
const HEAD_MAX: usize = 16 * 1024;
const IDLE: Duration = Duration::from_secs(30);
const HANDSHAKE: Duration = Duration::from_secs(10);
const CONNECTIONS: usize = 256;

fn var(key: &str) -> Option<String> {
    std::env::var(mkwmp_rules::PRODUCT.env(key)).ok().map(|v| v.trim().to_owned()).filter(|v| !v.is_empty())
}

/// The lobby's `server.toml` for `server <args>`, or None: a command without a lobby.
pub fn config_for(args: &[String]) -> Option<PathBuf> {
    match args.first().map(String::as_str) {
        Some("lobby") => Some(PathBuf::from(args.get(1).map_or("config/server.toml", String::as_str))),
        None | Some("host") => {
            // `server host` writes server.toml into its data folder, where vr.db is (unless MKWMP_VR_DB moves that).
            let program_dir = std::env::current_exe().ok().and_then(|e| e.parent().map(Path::to_owned));
            let flag = args.iter().position(|a| a == "--data").and_then(|i| args.get(i + 1)).cloned();
            let data = flag.or_else(|| var("DATA")).map(PathBuf::from).or_else(|| program_dir.map(|d| d.join(format!("{}-data", mkwmp_rules::PRODUCT.id))))?;
            Some(data.join("server.toml"))
        }
        _ => None,
    }
}

/// Serve the ghost port of the lobby `config` names, for as long as the process runs. `server host` writes its config
/// as it starts: it is read again until it can be.
pub async fn serve(config: PathBuf, records: Arc<Records>) {
    let port = match var("UGC_PORT").map(|p| p.parse::<u16>()) {
        None => DEFAULT_PORT,
        Some(Ok(p)) => p,
        Some(Err(_)) => {
            eprintln!("ghosts: {} is not a port: no ghost port", mkwmp_rules::PRODUCT.env("UGC_PORT"));
            return;
        }
    };
    if port == 0 {
        eprintln!("ghosts: no ghost port ({}=0): time-trial ghosts can't be uploaded or downloaded here", mkwmp_rules::PRODUCT.env("UGC_PORT"));
        return;
    }
    let mut waited = 0;
    let cfg = loop {
        match config::ServerConfig::load(&config) {
            Ok(c) => break c,
            Err(e) if waited >= 60 => {
                eprintln!("ghosts: no ghost port: {}: {e}", config.display());
                return;
            }
            Err(_) => {
                waited += 1;
                tokio::time::sleep(Duration::from_secs(1)).await;
            }
        }
    };
    let acceptor = match acceptor(&cfg.tls.cert, &cfg.tls.key) {
        Ok(a) => a,
        Err(e) => {
            eprintln!("ghosts: no ghost port: {e}");
            return;
        }
    };
    let bind = format!("{}:{port}", cfg.lobby.host);
    let listener = match TcpListener::bind(&bind).await {
        Ok(l) => l,
        Err(e) => {
            let level = if std::env::var_os("JOURNAL_STREAM").is_some() { "<3>" } else { "" };
            eprintln!("{level}ERROR ghosts: no ghost port: {bind}: {e}");
            return;
        }
    };
    let host = var("UGC_HOST").unwrap_or_else(|| DEFAULT_HOST.to_owned());
    records.set_base(&format!("https://{host}:{port}"));
    eprintln!("ghosts: ghost port on {bind} (TCP, HTTPS), links to https://{host}:{port}");
    run(listener, acceptor, records).await
}

/// Accept connections on `listener` until the process ends.
pub async fn run(listener: TcpListener, acceptor: TlsAcceptor, records: Arc<Records>) {
    let slots = Arc::new(tokio::sync::Semaphore::new(CONNECTIONS));
    loop {
        let Ok((tcp, peer)) = listener.accept().await else {
            tokio::time::sleep(Duration::from_millis(100)).await;
            continue;
        };
        let Ok(slot) = slots.clone().try_acquire_owned() else {
            drop(tcp);
            continue;
        };
        let (acceptor, records) = (acceptor.clone(), records.clone());
        tokio::spawn(async move {
            let _slot = slot;
            let _ = tcp.set_nodelay(true);
            match tokio::time::timeout(HANDSHAKE, acceptor.accept(tcp)).await {
                Ok(Ok(tls)) => {
                    if let Err(e) = connection(tls, &records).await {
                        if e.kind() != std::io::ErrorKind::UnexpectedEof {
                            eprintln!("ghosts: connection from {peer}: {e}");
                        }
                    }
                }
                Ok(Err(e)) => eprintln!("ghosts: TLS with {peer} failed: {e}"),
                Err(_) => {}
            }
        });
    }
}

/// The lobby's certificate, offering HTTP/1.1 (the game's HTTP client offers nothing else).
pub fn acceptor(cert: &Path, key: &Path) -> Result<TlsAcceptor, String> {
    let certs: Vec<CertificateDer<'static>> = CertificateDer::pem_file_iter(cert)
        .and_then(|i| i.collect::<Result<_, _>>())
        .map_err(|e| format!("certificate {}: {e}", cert.display()))?;
    let key = PrivateKeyDer::from_pem_file(key).map_err(|e| format!("key {}: {e}", key.display()))?;
    let provider = Arc::new(rustls::crypto::ring::default_provider());
    let mut cfg = rustls::ServerConfig::builder_with_provider(provider)
        .with_protocol_versions(&[&rustls::version::TLS13, &rustls::version::TLS12])
        .map_err(|e| e.to_string())?
        .with_no_client_auth()
        .with_single_cert(certs, key)
        .map_err(|e| e.to_string())?;
    cfg.alpn_protocols = vec![b"http/1.1".to_vec()];
    Ok(TlsAcceptor::from(Arc::new(cfg)))
}

fn now() -> u64 {
    SystemTime::now().duration_since(UNIX_EPOCH).map_or(0, |d| d.as_secs())
}

/// One request's head.
struct Head {
    method: String,
    target: String,
    length: usize,
    range: Option<String>,
    close: bool,
}

fn parse_head(text: &str) -> Result<Head, &'static str> {
    let mut lines = text.split("\r\n");
    let mut first = lines.next().unwrap_or_default().split(' ');
    let (Some(method), Some(target), Some(version)) = (first.next(), first.next(), first.next()) else { return Err("bad request line") };
    if !version.starts_with("HTTP/1.") {
        return Err("not HTTP/1");
    }
    let mut head = Head { method: method.to_owned(), target: target.to_owned(), length: 0, range: None, close: version == "HTTP/1.0" };
    for line in lines.filter(|l| !l.is_empty()) {
        let Some((name, value)) = line.split_once(':') else { return Err("bad header") };
        let value = value.trim();
        match name.trim().to_ascii_lowercase().as_str() {
            "content-length" => head.length = value.parse().map_err(|_| "bad Content-Length")?,
            "content-range" => head.range = Some(value.to_owned()),
            "transfer-encoding" if !value.eq_ignore_ascii_case("identity") => return Err("chunked bodies are not taken"),
            "connection" => head.close = value.eq_ignore_ascii_case("close"),
            _ => {}
        }
    }
    Ok(head)
}

fn reason(status: u16) -> &'static str {
    match status {
        200 => "OK",
        308 => "Resume Incomplete",
        400 => "Bad Request",
        403 => "Forbidden",
        404 => "Not Found",
        405 => "Method Not Allowed",
        410 => "Gone",
        411 => "Length Required",
        413 => "Payload Too Large",
        _ => "Error",
    }
}

/// Requests on one connection, kept alive until the client closes it or is idle for [`IDLE`].
pub async fn connection<S: AsyncRead + AsyncWrite + Unpin>(mut io: S, records: &Records) -> std::io::Result<()> {
    let mut buf: Vec<u8> = Vec::with_capacity(4096);
    loop {
        // the head
        let end = loop {
            if let Some(at) = buf.windows(4).position(|w| w == b"\r\n\r\n") {
                break at;
            }
            if buf.len() > HEAD_MAX {
                return answer(&mut io, 431, &[], b"", true).await;
            }
            let mut chunk = [0u8; 4096];
            let n = match tokio::time::timeout(IDLE, io.read(&mut chunk)).await {
                Ok(r) => r?,
                Err(_) => return Ok(()),
            };
            if n == 0 {
                return Ok(());
            }
            buf.extend_from_slice(&chunk[..n]);
        };
        let text = String::from_utf8_lossy(&buf[..end]).into_owned();
        buf.drain(..end + 4);
        let head = match parse_head(&text) {
            Ok(h) => h,
            Err(why) => return answer(&mut io, if why.contains("chunked") { 411 } else { 400 }, &[], why.as_bytes(), true).await,
        };
        if head.length > MAX_GHOST {
            return answer(&mut io, 413, &[], b"a ghost is 1 byte to 4 MiB", true).await;
        }
        // the body
        while buf.len() < head.length {
            let mut chunk = vec![0u8; (head.length - buf.len()).min(64 * 1024)];
            let n = match tokio::time::timeout(IDLE, io.read(&mut chunk)).await {
                Ok(r) => r?,
                Err(_) => return Ok(()),
            };
            if n == 0 {
                return Ok(());
            }
            buf.extend_from_slice(&chunk[..n]);
        }
        let body: Vec<u8> = buf.drain(..head.length).collect();
        let reply = records.http(&head.method, &head.target, head.range.as_deref(), &body, now());
        let shown = if head.method == "HEAD" { &[][..] } else { &reply.body[..] };
        let length = reply.body.len();
        let mut headers = reply.headers.clone();
        headers.push(("Content-Length".into(), length.to_string()));
        answer(&mut io, reply.status, &headers, shown, head.close).await?;
        if head.close {
            return Ok(());
        }
    }
}

async fn answer<S: AsyncWrite + Unpin>(io: &mut S, status: u16, headers: &[(String, String)], body: &[u8], close: bool) -> std::io::Result<()> {
    let mut out = format!("HTTP/1.1 {status} {}\r\n", reason(status));
    for (k, v) in headers {
        out.push_str(&format!("{k}: {v}\r\n"));
    }
    if !headers.iter().any(|(k, _)| k.eq_ignore_ascii_case("content-length")) {
        out.push_str(&format!("Content-Length: {}\r\n", body.len()));
    }
    if close {
        out.push_str("Connection: close\r\n");
    }
    out.push_str("\r\n");
    io.write_all(out.as_bytes()).await?;
    io.write_all(body).await?;
    io.flush().await
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn heads() {
        let h = parse_head("PUT /ugc/up/x?sig=1 HTTP/1.1\r\nHost: a\r\ncontent-length: 10\r\nContent-Range: bytes 0-9/10").unwrap();
        assert_eq!((h.method.as_str(), h.target.as_str(), h.length, h.range.as_deref(), h.close), ("PUT", "/ugc/up/x?sig=1", 10, Some("bytes 0-9/10"), false));
        assert!(parse_head("GET / HTTP/1.0").unwrap().close);
        assert!(parse_head("PUT / HTTP/1.1\r\nTransfer-Encoding: chunked").is_err());
        assert!(parse_head("GET /").is_err());
    }

    /// What the game's HTTP client does, over TLS 1.2 as the mod's client speaks it: one keep-alive connection, an
    /// upload in two parts with a status request between, then the ghost's download.
    #[tokio::test]
    async fn a_ghost_through_the_port() {
        use lobby::leaderboard as lb;
        use lobby::value::{Document, Fields, Value};
        use lobby::wire::{self, Msg};
        use mkwmp_rules::records::{ISSUE_ATTACHMENT, ISSUE_UPLOAD};

        let dir = std::env::temp_dir().join(format!("mkwmp-ghost-port-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        let cert = rcgen::generate_simple_self_signed(vec![DEFAULT_HOST.into()]).unwrap();
        std::fs::write(dir.join("c.pem"), cert.cert.pem()).unwrap();
        std::fs::write(dir.join("k.pem"), cert.key_pair.serialize_pem()).unwrap();
        let listener = TcpListener::bind("127.0.0.1:0").await.unwrap();
        let port = listener.local_addr().unwrap().port();
        let records = Arc::new(Records::memory());
        records.set_base(&format!("https://{DEFAULT_HOST}:{port}"));
        tokio::spawn(run(listener, acceptor(&dir.join("c.pem"), &dir.join("k.pem")).unwrap(), records.clone()));

        let mut roots = rustls::RootCertStore::empty();
        roots.add(cert.cert.der().clone()).unwrap();
        let mut cfg = rustls::ClientConfig::builder_with_provider(Arc::new(rustls::crypto::ring::default_provider()))
            .with_protocol_versions(&[&rustls::version::TLS12])
            .unwrap()
            .with_root_certificates(roots)
            .with_no_client_auth();
        cfg.alpn_protocols = vec![b"http/1.1".to_vec()];
        let connect = || async {
            let tcp = tokio::net::TcpStream::connect(("127.0.0.1", port)).await.unwrap();
            let name = rustls_pki_types::ServerName::try_from(DEFAULT_HOST).unwrap();
            tokio_rustls::TlsConnector::from(Arc::new(cfg.clone())).connect(name, tcp).await.unwrap()
        };
        async fn send<S: AsyncRead + AsyncWrite + Unpin>(s: &mut S, method: &str, path: &str, range: Option<&str>, body: &[u8]) -> (u16, String, Vec<u8>) {
            let range = range.map(|r| format!("Content-Range: {r}\r\n")).unwrap_or_default();
            let head = format!("{method} {path} HTTP/1.1\r\nHost: {DEFAULT_HOST}\r\n{range}Content-Length: {}\r\n\r\n", body.len());
            s.write_all(head.as_bytes()).await.unwrap();
            s.write_all(body).await.unwrap();
            let mut buf = Vec::new();
            let end = loop {
                let mut b = [0u8; 1024];
                let n = s.read(&mut b).await.unwrap();
                assert!(n > 0, "closed");
                buf.extend_from_slice(&b[..n]);
                if let Some(at) = buf.windows(4).position(|w| w == b"\r\n\r\n") {
                    break at;
                }
            };
            let head = String::from_utf8_lossy(&buf[..end]).into_owned();
            let length: usize = head.lines().find_map(|l| l.strip_prefix("Content-Length: ")).unwrap().parse().unwrap();
            let mut body = buf[end + 4..].to_vec();
            while body.len() < length {
                let mut b = [0u8; 4096];
                let n = s.read(&mut b).await.unwrap();
                body.extend_from_slice(&b[..n]);
            }
            (head[9..12].parse().unwrap(), head, body)
        }

        let me = "a1b2c3d4-0000-5000-8000-00000000000a";
        let link = records.call(ISSUE_UPLOAD, me, None, b"", now() as f64).unwrap().unwrap();
        let uri = wire::str_field(&link, 1).unwrap().unwrap();
        let path = uri.split_once(&format!(":{port}")).unwrap().1.to_owned();
        let ghost: Vec<u8> = (0..185_765u32).map(|i| (i % 251) as u8).collect();
        let mut s = connect().await;
        let (status, head, _) = send(&mut s, "PUT", &path, Some("bytes 0-99999/185765"), &ghost[..100_000]).await;
        assert_eq!(status, 308, "{head}");
        assert!(head.contains("Range: bytes=0-99999"), "{head}");
        assert_eq!(send(&mut s, "PUT", &path, Some("bytes */185765"), b"").await.0, 308);
        let (status, head, _) = send(&mut s, "PUT", &path, Some("bytes 100000-185764/185765"), &ghost[100_000..]).await;
        assert_eq!(status, 200, "{head}");

        let name = format!("users/{me}/publicItems/g1");
        let fields = Fields::new().with("course", Value::Int(7)).with("msec", Value::Int(90_000));
        let write = Msg::new().msg(1, &Msg::new().msg(1, &Document::new(&name, fields, 0).encode())).msg(5, &Msg::new().bytes(3, &uri));
        records.call(lb::COMMIT_STORED, me, None, &Msg::new().msg(1, &Msg::new().msg(1, &write)).into_bytes(), now() as f64).unwrap().unwrap();
        let link = records.call(ISSUE_ATTACHMENT, me, None, &Msg::new().bytes(1, &name).into_bytes(), now() as f64).unwrap().unwrap();
        let down = wire::str_field(&link, 1).unwrap().unwrap();
        let (status, head, body) = send(&mut s, "GET", down.split_once(&format!(":{port}")).unwrap().1, None, b"").await;
        assert_eq!(status, 200, "{head}");
        assert!(head.contains("x-goog-stored-content-length: 185765"), "{head}");
        assert_eq!(body, ghost);
        // a link of nothing
        assert_eq!(send(&mut s, "GET", "/ugc/dl/nope", None, b"").await.0, 404);
        let _ = std::fs::remove_dir_all(&dir);
    }

    #[test]
    fn the_host_s_config_is_in_its_data_folder() {
        let args = |a: &[&str]| a.iter().map(|s| s.to_string()).collect::<Vec<_>>();
        assert_eq!(config_for(&args(&["lobby", "x/server.toml"])), Some(PathBuf::from("x/server.toml")));
        assert_eq!(config_for(&args(&["host", "--data", "d"])), Some(PathBuf::from("d").join("server.toml")));
        assert_eq!(config_for(&args(&["seat"])), None);
    }
}
