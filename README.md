# Drazen — Real-World Asset Tokenization on Ethereum

Drazen turns real-world assets (a house, a gold reserve, a painting, a bond) into **ERC-20 tokens on the Ethereum Sepolia testnet**. Each asset gets its own token contract, a fixed supply, and a price per token. Investors buy fractional ownership in dollars, and the platform mints and settles their tokens on-chain.

The project has three parts. The core is a C++20 engine that tracks valuations, supply, cap tables and settlement. The on-chain layer is a set of permissioned Solidity contracts built with Foundry. A Dear ImGui desktop app drives the whole lifecycle: list an asset, deploy its token, issue tokens to investors, settle transfers on Sepolia, and report on what's been issued.

Senior capstone project — Northeastern State University, Fall 2026.

> **Scope.** This is a working prototype of the tokenization workflow, not a production securities platform. Assets and investors are sample data, and every token lives on a public testnet with no real value.

---

## Highlights

- **One token contract per asset.** When you add an asset in the app, an on-chain `AssetTokenFactory` deploys a new permissioned ERC-20 for it and reports back the contract address.
- **Fractional ownership with real pricing.** Each asset has a max supply and a price per token. Its valuation is supply × price, and investors buy whole tokens with dollars.
- **On-chain minting and settlement.** Mints and transfers are sent to Sepolia through Foundry's `cast`. The app waits for the block before it updates its books, and tx hashes are kept in the audit log.
- **Separate books for each asset.** Every asset has its own ledger, balances and supply cap, so minting one asset never touches another.
- **Financial reporting.** Live KPIs, a cap table with each holder's stake and dollar value, issued vs. unsold value, and a supply invariant check.
- **Chain-first consistency.** Tokens are recorded in SQLite only after the chain confirms them. If the chain and the database ever disagree, the app raises a `RECONCILE` alert that includes the tx hash.

## The financial model

Every tokenized asset is described by a few numbers. The demo's showcase asset is **Riverside Commons**, a 12-unit multi-family apartment building added on the Assets page:

| Field | Meaning | Riverside Commons (12 units) |
|---|---|---|
| `type` | Asset class | Real estate |
| `symbol` | Token ticker | RVSD |
| `maxSupply` | Tokens that can ever exist (enforced in C++ **and** on-chain) | 24,000 RVSD |
| `priceCents` | Price of one token, stored as integer cents | $100.00 |
| `valuationCents()` | `maxSupply × priceCents` | $2,400,000 (≈ $200,000 per unit) |
| `contractAddress` | The asset's token on Sepolia (empty = off-chain only) | Set when the factory deploys RVSD |

Supported asset classes: **Real estate, Commodity, Art, Bond, Other.**

**Issuing tokens (primary sale).** On the Mint page you choose an investor and enter an investment in dollars. The app shows a live quote:

```
Investment  $5,050
Tokens      50 RVSD         (whole tokens only: decimals() = 0)
Refund      $50.00          (leftover that doesn't buy a full token)
Supply      8,450 / 24,000
```

A mint is refused if it would push supply past `maxSupply`. All money is handled as integer cents and ownership as basis points, so floating-point rounding never enters the books.

**Cap table.** After the three demo issuances (see [Demo walkthrough](#demo-walkthrough)), the Reports page for RVSD shows:

| Holder | Tokens | Ownership | Value |
|---|---|---|---|
| Investor A | 6,000 | 25.00% | $600,000 |
| Investor B | 2,400 | 10.00% | $240,000 |
| Investor C | 50 | 0.20% | $5,000 |
| **Issued** | **8,450** | | **$845,000 of $2,400,000** |

Investor A is at the 25% ownership cap, so any transfer that would give A more RVSD is rejected. The remaining 15,550 tokens ($1,555,000) are unsold.

**Reporting.** For the active asset, the Reports page shows:

- **KPIs.** Asset value, token price, tokens minted vs. supply, holders, transfers settled, and audit entries.
- **Cap table.** Each holder's balance, ownership %, and dollar value at the token price.
- **Issuance.** Value issued vs. total valuation, and unsold tokens.
- **Supply invariant.** The sum of all balances must equal total minted.
- **Transfer summary.** Settled vs. rejected transfers.

## Smart contracts (`chain/`)

Both contracts are written in Solidity 0.8.24 on OpenZeppelin 5.1 (`ERC20` + `Ownable`), and Foundry builds and tests them.

| Contract | Purpose |
|---|---|
| `MapleStreetToken` (MAPLE) | Permissioned ERC-20 for the flagship property. `MAX_SUPPLY = 1600`, the same number the C++ ledger uses. |
| `AssetTokenFactory` | Deployed once. `createAssetToken(name, symbol, maxSupply)` deploys a new `AssetToken` and records it in `tokenOf[symbol]`. Each symbol can have only one token. |
| `AssetToken` | Same design as MAPLE, but the name, symbol and an `immutable MAX_SUPPLY` are set at creation. |

**Token design**

| Function | Access | What it does |
|---|---|---|
| `decimals()` | public | Returns `0`, so one token = one indivisible share |
| `setWhitelisted(account, allowed)` | owner | Approves a wallet, or freezes it by removing it |
| `mint(to, amount)` | owner | Issues new tokens, reverting with `exceeds max supply` past the cap |
| `forcedTransfer(from, to, amount)` | owner | Moves tokens for investors. The platform acts as **transfer agent**. |
| `_update(...)` (override) | internal | Runs on every mint and transfer, and reverts unless both sides are whitelisted |

The platform wallet owns every token and acts as the transfer agent, the way regulated tokenized securities work in practice. Investors never need ETH or private keys. Even if someone calls the ERC-20 `transfer()` directly, tokens still can't reach a wallet that isn't whitelisted. Every whitelist change and forced transfer emits an event (`WhitelistUpdated`, `ForcedTransfer`), which gives a full on-chain audit trail.

**Deployed on Sepolia**

- MAPLE token: [`0x34EF485575017C9c191aA45D1628A4378855d1F3`](https://sepolia.etherscan.io/address/0x34EF485575017C9c191aA45D1628A4378855d1F3)
- AssetTokenFactory: [`0x9Bd9e84c5ac3Ed43606c44820D7dEBD22Ada3425`](https://sepolia.etherscan.io/address/0x9Bd9e84c5ac3Ed43606c44820D7dEBD22Ada3425)

See [`chain/README.md`](chain/README.md) for building, testing and seeding the contracts.

## Blockchain integration

`OnChainBridge` is the only C++ class that talks to the chain. It drives Foundry's `cast` and signs every transaction with the platform's encrypted Foundry keystore.

| Action | On-chain call | Notes |
|---|---|---|
| Add an asset | `AssetTokenFactory.createAssetToken` | Waits for the block (~15 s), then reads the new token address from `tokenOf` |
| Register a holder | `setWhitelisted(wallet, true)` | Runs in a background queue. Wallets that are already approved are skipped. |
| Mint | `mint(wallet, amount)` | Whitelists the wallet first if its job is still queued |
| Transfer | `forcedTransfer(from, to, amount)` | `cast` simulates the call first, so a transfer that would revert fails immediately and costs no gas |
| Check connection | block number, ETH balance, `totalSupply()` | Shown on the On-Chain page |

**Engineering details**

- **Off the UI thread.** Chain calls run on background threads (`std::async`), and the GUI checks them every frame, so the app never freezes while it waits for a block.
- **Nonce safety.** Every transaction comes from the same platform wallet, so sends are serialized behind a mutex and retried if the RPC returns an already-used nonce.
- **Chain first, then the books.** A mint or transfer is written to SQLite and the in-memory ledger only after it's confirmed in a block. If the chain succeeds but the database write fails, the app logs a `RECONCILE` entry with the tx hash, so on-chain and off-chain state can always be matched up.
- **Etherscan links** for the latest transaction and each asset's token contract.
- **Off-chain mode.** With the On-chain switch off, the whole platform runs locally on SQLite, which is handy for demos without a network.

## Settlement flow

```
            ┌──────────────────────── RWA GUI (Dear ImGui) ────────────────────────┐
            │ Assets · Holders · Mint · Transfer · Reports · On-Chain · Audit      │
            └──────────────────────────────┬───────────────────────────────────────┘
                                           │ submit(from, to, amount)
                                ┌──────────▼──────────┐
                                │ TransferCoordinator │
                                └──────────┬──────────┘
   1. begin()          balance check ── Ledger (per asset, via AssetBook)
                       eligibility ──── ComplianceEngine
                       place hold ───── CustodyModule (tokens reserved)
   2. settleOnChain()  background thread, only if On-chain is on
                       OnChainBridge ── cast ── Sepolia AssetToken.forcedTransfer()
                       wait for block confirmation
   3. finish()         SQLite first ── then Ledger ── release hold
                       (any failure → hold cancelled, nothing moves)
   Every step ──────── Audit log (append-only, saved to SQLite, includes tx hashes)
```

Tokens stay in **custody** from approval until settlement. Settlement either **releases** them (the transfer is final on-chain and in the books) or **cancels** the hold, so a failed transaction can never leave tokens half-moved.

## Investor eligibility

Before tokens move, a small rule engine checks that the investors are eligible: KYC verified, permitted jurisdiction, lock-up expired, and no one holding more than 25% of an asset's supply. The rules are polymorphic subclasses of `ComplianceRule`, so you add a rule by writing a subclass without changing the engine. Only eligible holders get whitelisted on-chain, so the C++ rules and the contract's whitelist enforce the same boundary at two layers.

## Repository layout

```
RWA Tokenization/        core library: assets, ledger, holders, custody, transfer coordinator,
                         eligibility rules, audit, SQLite database (+ a console test run)
RWA GUI/                 Dear ImGui desktop app, OnChainBridge (Sepolia via cast), Gmail notifier
RWA Tests/               unit + integration tests for every module
chain/                   Solidity contracts (Foundry): permissioned ERC-20 + per-asset token factory
imgui/                   Dear ImGui (git submodule)
RWA Tokenization.xcodeproj
```

## Building and running (macOS)

**Requirements:** Xcode (C++20) and Homebrew `glfw`. libcurl, SQLite and OpenGL ship with macOS. For on-chain features you also need [Foundry](https://getfoundry.sh) (`cast`), a Sepolia RPC URL (e.g. Alchemy), and a little Sepolia ETH in the platform wallet.

```bash
git clone --recurse-submodules https://github.com/maleniamfalcon/RWA-Tokenization--Capstone.git
brew install glfw
open "RWA Tokenization.xcodeproj"
```

| Scheme | What it runs |
|---|---|
| **RWA GUI** | The desktop app |
| **RWA Tests** | The test suite. Exit code 0 means every check passed. |
| **RWA Tokenization** | A console test run that registers a few sample holders with the core library |

### Environment variables

Set these in Xcode under **Product → Scheme → Edit Scheme → Run → Arguments → Environment Variables**.

| Variable | Needed for | Notes |
|---|---|---|
| `RWA_DB_PATH` | everything | Full path to the SQLite file. It's created, and the schema upgraded, on first open. |
| `RWA_RPC_URL` | on-chain | Sepolia RPC URL |
| `RWA_KEYSTORE_ACCOUNT` | on-chain | Foundry keystore name (`cast wallet import`) |
| `RWA_KEYSTORE_PASSWORD_FILE` | on-chain | Path to the file holding that keystore's password |
| `RWA_FACTORY_ADDRESS` | new assets on-chain | AssetTokenFactory address, so each new asset gets its own token |
| `RWA_CAST` | optional | Path to `cast` (default `~/.foundry/bin/cast`) |
| `RWA_GMAIL_USER` | email | Gmail address that sends receipts and verification codes |
| `RWA_GMAIL_APP_PASSWORD` | email | 16-letter Gmail app password (not your normal password) |

Without the on-chain or email variables, the app still runs fully off-chain and shows what's missing. The `RWA GUI` scheme file is git-ignored because it holds these secrets, so on a fresh clone you'll need to set the scheme's variables again.

### Demo walkthrough

This walkthrough tokenizes **Riverside Commons**, a 12-unit multi-family building, from listing to settlement. Following it step by step reproduces every number in [The financial model](#the-financial-model). With On-chain on, each token creation, mint and transfer takes about 12–15 seconds to confirm on Sepolia. For the email steps, tick **Email transfer receipts** on the Holders page.

**1. List the asset (Assets page).** The MAPLE property ($80,000 · 1,600 tokens · $50) loads at startup. Add Riverside Commons:

| Field | Value |
|---|---|
| Name | Riverside Commons (12 units) |
| Symbol | `RVSD` |
| Type | Real estate |
| Total tokens | 24,000 |
| Price per token | $100.00 |
| Create its token on Sepolia | ✔ (needs `RWA_FACTORY_ADDRESS`) |

The preview shows an **Asset value of $2,400,000**, about $200,000 per unit. Click **Add asset and create token**. The factory deploys the RVSD `AssetToken`, the app fills in its contract address, and RVSD becomes the active asset.

**2. Register investors (Holders page).** Add three investors, A, B and C. Each one needs to be KYC verified, live in a permitted country, have no active lock-up, and have a wallet and a verified email. Their wallets are whitelisted on the RVSD token in the background, and you can watch the queue on the On-Chain page.

**3. Issue tokens (Mint page).** With RVSD active, mint to each investor in this order:

| Investor | Investment | Tokens | Refund | Supply after |
|---|---|---|---|---|
| A | $600,000 | 6,000 | $0.00 | 6,000 / 24,000 |
| B | $240,000 | 2,400 | $0.00 | 8,400 / 24,000 |
| C | $5,050 | 50 | **$50.00** | **8,450 / 24,000** |

Investor C's mint shows the whole-token rounding: $5,050 buys 50 tokens at $100, and the leftover $50 is refunded.

**4. Review the cap table (Reports page).**

| Holder | Tokens | Ownership | Value |
|---|---|---|---|
| Investor A | 6,000 | 25.00% | $600,000 |
| Investor B | 2,400 | 10.00% | $240,000 |
| Investor C | 50 | 0.20% | $5,000 |
| **Issued** | **8,450** | | **$845,000 of $2,400,000** |

The page also reports **15,550 unsold tokens ($1,555,000)**, and the supply invariant passes because balances add up to 8,450 minted.

**5. Hit the ownership cap (Transfer page).** Transfer **1 RVSD from B to A**. Investor A already holds exactly 25% (6,000 of 24,000), so the Ownership Cap Rule rejects it. Nothing goes on-chain, the audit log records the rejection, and B gets an email explaining why.

**6. Settle a transfer on-chain (Transfer page).** Transfer **400 RVSD from B to C**. The tokens are held in custody, settled on Sepolia with `forcedTransfer`, then written to the books, and both investors get an email receipt. The cap table updates to:

| Holder | Tokens | Ownership | Value |
|---|---|---|---|
| Investor A | 6,000 | 25.00% | $600,000 |
| Investor B | 2,000 | 8.33% | $200,000 |
| Investor C | 450 | 1.87% | $45,000 |

Total issued stays at 8,450, because a transfer moves ownership without changing supply.

**7. Verify on-chain (On-Chain page).** Click **Check connection** to see the latest block, the platform wallet's ETH, and RVSD's on-chain `totalSupply()`, which should read 8,450 to match the app. Then open the last transaction and the RVSD token contract on Etherscan.

## Tests

- **C++ (`RWA Tests`).** The ledger and supply cap, the asset book's per-asset isolation, the transfer coordinator (settle, reject, database failure), whitelist jobs, the eligibility rules, and the SQLite layer, including constraint violations. Error lines printed during the run come from tests that send bad input on purpose.
- **Solidity (`forge test` in `chain/`).** Whole tokens only, mint to whitelisted and non-whitelisted wallets, the max-supply cap, forced transfers (allowed, to an unapproved wallet, by a non-owner), direct investor transfers to an unapproved wallet, and freezing a removed wallet.

## Tech stack

Solidity 0.8.24 · OpenZeppelin 5.1 · Foundry (`forge`, `cast`) · Ethereum Sepolia · C++20 · SQLite · Dear ImGui + GLFW + OpenGL 3 · libcurl (Gmail SMTP)

## Author

Ubaid Khan — B.S. Computer Science, Northeastern State University
