// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 Alexandre and contributors. See LICENSE and NOTICE.
//! The MKWMP server, `server` (`server.exe` on Windows): the shared NPLN server program (`npln/rust/server`, which says
//! what its commands are) as MKWMP, with MKW's rules, the players' VR (`vr.db` beside the lobby's `server.toml`, or
//! the file `MKWMP_VR_DB` names), and the time trials' records and ghosts (`records.db` and `ghosts/` beside `vr.db`;
//! the ghost port, [`ghosts`]).

mod ghosts;

#[tokio::main]
async fn main() {
    let args: Vec<String> = std::env::args().skip(1).collect();
    let rules = mkwmp_rules::WorldRules::with_records(mkwmp_rules::vr::for_command(&args), mkwmp_rules::records::Records::for_command(&args));
    if let Some(config) = ghosts::config_for(&args) {
        tokio::spawn(ghosts::serve(config, rules.records()));
    }
    // The mod and the server are released together with one version: a mod older than this server gets no seat.
    seat::modver::deny_mods_older_than_server();
    npln_server::run(mkwmp_rules::PRODUCT, std::sync::Arc::new(rules)).await
}
