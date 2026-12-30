# Network configuration and recovery implementation plan

**Goal:** Persist validated network settings across power cycles and recover forgotten addresses on the local link.

**Architecture:** Reserve two independent flash sectors for checksummed, generation-numbered records; never erase the last valid record. Add a bounded UDP broadcast discovery/configuration service, addressed to the STM32 unique ID, alongside existing Modbus TCP. A host dialog discovers devices on a selected IPv4 interface, validates and sends configuration, and verifies the device after restart.

**Constraints:** Preserve the current rollback baseline and all unrelated changes. Protect IO-config sectors; reserve network sectors in linker settings. Do not claim hardware or power-interruption validation without physical tests. User confirmation is required in the UI before applying network settings; discovery is local-link only.

## Tasks

- [ ] Add native tests for record validation, sequence selection and interrupted writes; implement the portable record codec.
- [ ] Integrate storage, local-link UDP protocol, unique device identity and deferred restart in the Ethernet task; reserve flash and compile with Keil.
- [ ] Add host discovery/configuration dialog and protocol validation; compile and exercise protocol tests.
- [ ] Verify original acquisition/control tests and document real-device, reset and power-loss tests and limitations.
