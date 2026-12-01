# Drazen — Solidity contracts (Foundry)

These are the on-chain half of the RWA tokenization capstone. The C++ app ([`../README.md`](../README.md)) runs the full compliance rule set. These contracts enforce the hard minimum on-chain, so tokens can never reach an unapproved wallet, even outside the app.

## Contracts

**`src/MapleStreetToken.sol` — MAPLE.** A permissioned ERC-20 for the sample property *1427 Maple St, Tulsa OK*.
- `decimals() = 0`: whole tokens only, one token = one share.
- A fixed max supply.
- `setWhitelisted(account, allowed)` (owner only). Only whitelisted wallets can receive or send tokens, and removing a wallet from the whitelist freezes it.
- `mint(to, amount)` (owner only), capped at max supply.
- `forcedTransfer(from, to, amount)` (owner only). This is how the platform settles a transfer the C++ engine approved. Investor wallets never need to sign.
- Every whitelist change and forced transfer emits an event, giving an on-chain audit trail.

**`src/AssetTokenFactory.sol` — `AssetTokenFactory` + `AssetToken`.** Creates the same kind of permissioned token for every new asset added in the GUI (`createAssetToken(name, symbol, maxSupply)`), so each asset has its own contract and balances.

## Deployed on Sepolia

- MAPLE: [`0x34EF485575017C9c191aA45D1628A4378855d1F3`](https://sepolia.etherscan.io/address/0x34EF485575017C9c191aA45D1628A4378855d1F3)
- AssetTokenFactory: [`0x9Bd9e84c5ac3Ed43606c44820D7dEBD22Ada3425`](https://sepolia.etherscan.io/address/0x9Bd9e84c5ac3Ed43606c44820D7dEBD22Ada3425)

## Build and test

Requires [Foundry](https://getfoundry.sh). Dependencies are git submodules (forge-std v1.17.0, OpenZeppelin Contracts v5.1.0). A `git clone --recurse-submodules` of the main repo fetches them; otherwise run `git submodule update --init --recursive`.

```bash
cd chain
forge build
forge test
```

`test/MapleStreetToken.t.sol` covers: whole tokens only, minting to whitelisted and non-whitelisted wallets, the max-supply cap, forced transfers (allowed, to a non-whitelisted wallet, by a non-owner), an investor sending to an unapproved wallet, and freezing a removed wallet.

## Seeding the demo investors

`seed.sh` gives 12 sample investors deterministic demo wallets, then whitelists and mints to the approved ones on Sepolia. It writes `wallets.csv` (holder ID → demo address). It's safe to re-run, because it checks the chain and skips anything already done.

```bash
# .env (git-ignored): SEPOLIA_RPC_URL, PRIVATE_KEY, TOKEN_ADDRESS
set -a; source .env; set +a
bash seed.sh
```

The demo wallets are derived from the holder ID (`keccak("maple-demo-<id>")`). They belong to fictional investors and hold no real value.
