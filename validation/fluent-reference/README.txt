Optional development-only reference, never linked into C apps.
From the C project root: cargo run --release --manifest-path validation/fluent-reference/Cargo.toml
It runs the actual pinned upstream i18n.rs with a minimal Locale stand-in and empty preferred-language list, isolating message formatting.
Framework locale content has independent original-table tests.
Original revision f4a1586cfb76d04543f7b0e1c56543852edfc572.
Reference dependencies pinned by Cargo.lock.
