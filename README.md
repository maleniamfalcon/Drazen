# Draza — RWA Tokenization Compliance & Settlement Engine

A C++20 prototype of how a real-world asset (RWA) platform decides whether a token transfer is allowed, and then settles it on-chain. A transfer request passes through a rule-based compliance engine, is held in custody, is optionally settled as an ERC-20 transfer on the Ethereum **Sepolia** testnet, and is then recorded in SQLite and an append-only audit log. A Dear ImGui desktop app drives the whole workflow.

Senior capstone project — Northeastern State University, Fall 2026.

> **Scope.** This demonstrates the *workflow*, not production compliance. The rules (KYC, jurisdiction, lock-up, ownership cap) are simplified and hypothetical, investors are sample data, and all tokens live on a public testnet with no real value.

---

## What it does

- **Holder registry.** Registers investors with KYC status, jurisdiction, lock-up date, wallet and a verified email (6-digit code sent by Gmail).
- **Multiple assets.** Each asset (real estate, commodity, art, bond…) has its own ledger, supply cap and token price. Minting one asset never touches another's balances.
- **Compliance engine.** Every transfer is checked against four rules. All results are recorded, not just the first failure.
- **Custody holds.** Approved tokens are held until settlement succeeds (released) or fails (cancelled).
- **On-chain settlement (optional).** With the On-chain switch on, the transfer is sent to the asset's permissioned ERC-20 on Sepolia, and the app waits for the block before updating local state.
- **Persistence and audit.** Holders, assets, balances, mints, transfers and every compliance decision are saved to SQLite.
- **Reports.** Cap table, minted vs. max supply, a balance-invariant check, and a transfer summary.
- **Email notifications.** Receipts for settled transfers, plus a rejection email that lists the failed rules.

## Architecture

```
            ┌──────────────────────── RWA GUI (Dear ImGui) ────────────────────────┐
            │ Holders · Mint · Transfer · Audit · Reports · On-Chain · Assets      │
            └──────────────────────────────┬───────────────────────────────────────┘
                                           │ submit(from, to, amount)
                                ┌──────────▼──────────┐
                                │ TransferCoordinator │
                                └──────────┬──────────┘
   1. begin()  ── lookup holders ─ HolderRegistry
               ── balance check ── Ledger (per asset, via AssetBook)
               ── run rules ────── ComplianceEngine ─┬─ KYCRule
               │                                     ├─ JurisdictionRule
               │                                     ├─ LockupRule
               │                                     └─ OwnershipCapRule (25%)
               ── place hold ───── CustodyModule
   2. settleOnChain()  (background thread, only if On-chain is on)
               ── OnChainBridge ── Foundry `cast` ── Sepolia AssetToken.forcedTransfer()
   3. finish() ── Database (SQLite) first ── then Ledger ── release hold
   Every step ─── Audit (append-only, also saved to SQLite)
```

### Key design decisions

- **Rules are polymorphic.** `ComplianceRule` is an abstract base class with a pure virtual `evaluate()`. The engine owns rules as `std::vector<std::unique_ptr<ComplianceRule>>` and calls each one through dynamic dispatch. A new rule is a new subclass, and the engine itself doesn't change (Open/Closed Principle).
- **Three-step settlement.** `begin()` and `finish()` are fast and run on the UI thread. `settleOnChain()` waits for a block, so it runs on a background thread and touches only the bridge, using wallet and token addresses copied in `begin()`.
- **Database before ledger.** `finish()` writes SQLite first. If that write fails, the in-memory ledger hasn't moved and the hold is cancelled. If a transaction is on-chain but the write fails, the audit log records a `RECONCILE` entry with the tx hash.
- **Two layers of enforcement.** The C++ engine enforces the full rule set. The token contract enforces the hard minimum on-chain: only whitelisted wallets can hold or receive tokens, and only the platform (contract owner) can mint or force transfers.

## Repository layout

```
RWA Tokenization/        core library: holders, ledger, assets, rules, engine, custody,
                         audit, database, transfer coordinator (+ a small console demo)
RWA GUI/                 Dear ImGui desktop app, OnChainBridge (Sepolia via cast), Gmail notifier
RWA Tests/               unit + integration tests for every module (106 checks)
chain/                   Solidity contracts (Foundry): permissioned ERC-20 + per-asset token factory
imgui/                   Dear ImGui (git submodule)
RWA Tokenization.xcodeproj
```

## Smart contracts (`chain/`)

| Contract | Purpose |
|---|---|
| `MapleStreetToken` (MAPLE) | Permissioned ERC-20 for the sample property *1427 Maple St, Tulsa OK*. Whole tokens only, whitelist-gated, owner-only mint and `forcedTransfer`. |
| `AssetTokenFactory` / `AssetToken` | Creates a new permissioned token for each asset added in the GUI. |

Deployed on Sepolia:

- MAPLE token: [`0x34EF485575017C9c191aA45D1628A4378855d1F3`](https://sepolia.etherscan.io/address/0x34EF485575017C9c191aA45D1628A4378855d1F3)
- AssetTokenFactory: [`0x9Bd9e84c5ac3Ed43606c44820D7dEBD22Ada3425`](https://sepolia.etherscan.io/address/0x9Bd9e84c5ac3Ed43606c44820D7dEBD22Ada3425)

See [`chain/README.md`](chain/README.md) for building, testing and seeding the contracts.

## Building and running (macOS)

**Requirements:** Xcode (C++20), and Homebrew packages `glfw` (GUI). libcurl, SQLite and OpenGL come with macOS. For on-chain features you also need [Foundry](https://getfoundry.sh) (`cast`).

```bash
git clone --recurse-submodules https://github.com/maleniamfalcon/RWA-Tokenization--Capstone.git
brew install glfw
open "RWA Tokenization.xcodeproj"
```

The project has three schemes:

| Scheme | What it runs |
|---|---|
| **RWA GUI** | The desktop app |
| **RWA Tests** | The test suite. Exit code 0 means every check passed. |
| **RWA Tokenization** | A minimal console demo of the core library |

### Environment variables

Set these in Xcode under **Product → Scheme → Edit Scheme → Run → Arguments → Environment Variables**.

| Variable | Needed for | Notes |
|---|---|---|
| `RWA_DB_PATH` | everything | Full path to the SQLite file. It's created, and the schema upgraded, on first open. |
| `RWA_GMAIL_USER` | email | Gmail address that sends notifications |
| `RWA_GMAIL_APP_PASSWORD` | email | 16-letter Gmail app password (not your normal password) |
| `RWA_RPC_URL` | on-chain | Sepolia RPC URL (e.g. Alchemy) |
| `RWA_KEYSTORE_ACCOUNT` | on-chain | Foundry keystore name (`cast wallet import`) |
| `RWA_KEYSTORE_PASSWORD_FILE` | on-chain | Path to the file holding that keystore's password |
| `RWA_FACTORY_ADDRESS` | optional | AssetTokenFactory address, so new assets get their own token |
| `RWA_CAST` | optional | Path to `cast` (default `~/.foundry/bin/cast`) |

Without the email or on-chain variables, the app still runs fully off-chain and shows what's missing. The `RWA GUI` scheme file is git-ignored because it holds these secrets, so you'll need to create the scheme's variables on a fresh clone.

### Demo walkthrough

1. **Holders** — register a few investors (each verifies an email with a 6-digit code). Make at least one without KYC and one in a restricted country. Holders saved earlier load from the database at startup.
2. **Mint** tokens of the active asset to a few holders.
3. **Transfer** between holders and watch each rule's verdict. Then try a blocked case, such as an unverified or restricted holder, or a transfer over the 25% ownership cap.
4. **Audit** shows every decision. **Reports** shows the cap table and supply invariant.
5. Turn on **On-Chain** and repeat a transfer. The audit log records the Sepolia tx hash, and the On-Chain page links to the token on Etherscan.

## Tests

`RWA Tests` covers each rule, the ledger, the asset book, the transfer coordinator (approve, reject, database failure), whitelist jobs, and the SQLite layer, including constraint violations. Current result: **106 passed, 0 failed.** Error lines printed during the run come from tests that send bad input on purpose.

The Solidity contracts have their own Foundry tests (`forge test` in `chain/`).

## Tech stack

C++20 · Dear ImGui + GLFW + OpenGL 3 · SQLite · libcurl (Gmail SMTP) · Solidity 0.8.24 · OpenZeppelin 5.1 · Foundry · Ethereum Sepolia

## Author

Ubaid Khan — B.S. Computer Science, Northeastern State University
