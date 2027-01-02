# Client compatibility

The extension's native wire constants live in `HRO_Fishing_UI/hro_client_compatibility.h`. The HikariRO emulator's `src/custom/hro_client_compatibility.hpp` owns the verified client dates and packet capability policy. Do not duplicate its allowlist in the DLL. Compatible native traffic and server-originated markers must be verified with the actual new client before deployment.

The native packet injection paths are equipment NPC replies/catalogue details and Daily Rewards claims. Fishing, albums, recipe book, and custom storage use the existing server markers and/or normal client commands. The header groups their shared native text framing. A new date alone is not proof of wire compatibility; compare opcodes, lengths, offsets, obfuscation and server fallback, then run the portable protocol tests and test the rebuilt DLL in-game.
