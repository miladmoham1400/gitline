# Product and Technical Decisions

## Open Items for GL-001

| Topic | Draft starting point | What to record |
| --- | --- | --- |
| Name and branding | GitLane is a working name. The current directory is named gitline. | Product name, package identifier, and original visual identity |
| License | MIT or GPLv3 | Selected license, distribution requirements for packaged components, and a LICENSE file after the decision |
| User interface | Qt 6 and QML, with Qt Widgets as an option | Choice and its implications for the graph, design, and packaging |
| Git backend | libgit2 for reads and the Git CLI for writes | Choice and updates to affected tasks if the backend changes |
| Dependencies | CMake with vcpkg or Conan | Dependency manager, version locking policy, and CI setup |
| Operating systems | CI on all three platforms. The v0.1 release scope is open. | Operating systems, architectures, and package formats for each release |
| AI | Include in v1.0 or defer to v1.1 | Target release |
| Repository health | Listed in M8 and identified elsewhere as a post-v1.0 candidate | Target release |
| Package size budget | The spec has no numerical size target. | Measurement procedure in GL-003 and per-artifact limits based on the first build |
| Git installation | The spec uses system Git for write operations. | Minimum supported Git version, dependency policy, and how the released app detects Git |

## Planning Decisions

- Record turns and handoffs in Git. Use STATUS.md for task status and docs/tasks.md for scope and acceptance criteria.
- Schedule the write queue and minimum recovery infrastructure in M2. Continue with the full undo experience and advanced operations in M4.
- Begin packaging and measuring size in M0. Test actual release artifacts before v0.1.
- Record future changes below with the date, task ID, rationale, and impact on subsequent work.
