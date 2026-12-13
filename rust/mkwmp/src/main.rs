//! The MKWMP server, `server` (`server.exe` on Windows): the shared NPLN server program (`npln/rust/server`, which says
//! what its commands are) as MKWMP, with MKW's rules and the players' VR (`vr.db` beside the lobby's `server.toml`, or
//! the file `MKWMP_VR_DB` names).

#[tokio::main]
async fn main() {
    let args: Vec<String> = std::env::args().skip(1).collect();
    let rules = mkwmp_rules::WorldRules::new(mkwmp_rules::vr::for_command(&args));
    npln_server::run(mkwmp_rules::PRODUCT, std::sync::Arc::new(rules)).await
}
