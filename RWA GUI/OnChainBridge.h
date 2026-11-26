//
//  OnChainBridge.h
//  RWA GUI
//
//  The only class that talks to the blockchain. It runs Foundry's `cast` command
//  (the same one you used in Terminal) and reads back what it prints.
//
//  Settings come from environment variables, set in Xcode:
//  Product > Scheme > Edit Scheme > Run > Arguments > Environment Variables
//      RWA_RPC_URL                 your Alchemy Sepolia URL (same as SEPOLIA_RPC_URL in .env)
//      RWA_KEYSTORE_ACCOUNT        the Foundry keystore name, e.g. rwa-platform (cast wallet import)
//      RWA_KEYSTORE_PASSWORD_FILE  full path to the file holding that keystore's password
//      RWA_FACTORY_ADDRESS         (optional) the AssetTokenFactory that creates a token per asset
//      RWA_CAST                    (optional) full path to cast; default ~/.foundry/bin/cast
//
//  Holder wallets (holder.wallet) and each asset's token contract (asset.contract_address)
//  live in the database; the coordinator passes them in.
//

#pragma once
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <vector>

// What happened when we asked the chain to do something.
struct ChainResult {
    bool ok = false;
    std::string txHash;         // 0x... (66 characters) when ok
    std::string error;          // why it failed, when not ok
    std::string tokenAddress;   // createAssetToken: the new token's address
};

// One "approve this holder's wallet on this asset's token" request.
struct WhitelistJob {
    std::string holderId;
    std::string wallet;
    std::string symbol;         // for messages, e.g. "PAXG"
    std::string token;          // the asset's token contract
};

class OnChainBridge {
public:
    OnChainBridge();                                   // reads the environment variables

    // ---- Setup ----

    bool isConfigured() const;                         // all settings present and cast installed
    std::string setupProblem() const;                  // what's missing, in plain words ("" if nothing)

    // "" if new tokens can be created through the factory, otherwise what's missing.
    std::string factoryProblem() const;

    // The On-chain switch.
    void setEnabled(bool on) { enabled_ = on; }
    bool enabled() const { return enabled_; }

    // ---- Transactions (each blocks the calling thread until it's in a block) ----

    // Asks the factory (RWA_FACTORY_ADDRESS) to create a token for a new asset, waits for the
    // block (about 15 s), then reads the new token's address back.
    ChainResult createAssetToken(const std::string& name, const std::string& symbol, uint64_t maxSupply) const;

    // Mints 'amount' new tokens to 'wallet' on 'token' and waits for the block (about 15 s).
    // If the wallet isn't whitelisted on that token yet (its whitelist job may still be queued),
    // it's approved first, so the mint can't fail with "receiver not whitelisted".
    // The caller must only pass wallets of approved holders.
    ChainResult mintOnChain(const std::string& token, const std::string& wallet, uint64_t amount);

    // Moves tokens on Sepolia with the contract's forcedTransfer and waits until the
    // transaction is in a block (about 12 s). cast first simulates it, so a transfer the
    // contract would refuse fails right away, before anything is sent.
    // The GUI calls it from a background thread. 'token' is the asset's token contract.
    ChainResult sendForcedTransfer(const std::string& token, const std::string& fromWallet,
                                   const std::string& toWallet, uint64_t amount);

    // ---- Whitelisting (in the background) ----

    // Approves each job's wallet on its token (setWhitelisted(wallet, true)), one at a time in
    // the background. Wallets that are already approved are skipped, so asking twice is harmless.
    // Can be called while earlier jobs are still running: new jobs join the queue.
    void whitelistAsync(const std::vector<WhitelistJob>& jobs);
    std::string whitelistStatus() const;               // what the queue is doing now, or the last result
    std::vector<std::string> whitelistLog() const;     // the most recent results, newest last

    // ---- Status, for the On-Chain page ----

    // Button "Check connection": block number, platform wallet ETH and the token's on-chain
    // supply ("" token = skip the supply), in the background.
    void checkConnectionAsync(const std::string& token, const std::string& symbol);
    std::string connectionStatus() const;

    // The most recent on-chain transfer or mint.
    std::string lastTxHash() const;
    std::string lastTxStatus() const;                  // "Waiting for confirmation...", "Confirmed in block ...", "Reverted ..."

    std::string txUrl(const std::string& hash) const;     // Etherscan page for a transaction
    std::string tokenUrl(const std::string& token) const; // Etherscan page for a token contract

private:
    // Runs `cast <args>` and returns everything it printed. 'ok' is false if cast failed.
    std::string runCast(const std::string& args, bool& ok) const;
    // Runs `cast send <args>`, retrying if the RPC server hands out an already-used nonce.
    // The caller must hold sendMutex_.
    std::string runSend(const std::string& args, bool& ok) const;
    std::string signerArgs() const;                    // " --account ... --password-file ..." for cast
    void setLastTx(const std::string& hash, const std::string& status);   // thread-safe
    void whitelistWorker();                            // background: drains whitelistQueue_
    std::string whitelistOne(const WhitelistJob& job) const;   // one job; returns a log line

    std::string rpc_, account_, passwordFile_, cast_, factory_;
    bool enabled_ = false;

    // Every transaction is signed by the same platform wallet and needs that wallet's next
    // "nonce" (transaction counter). Two sent at once would take the same nonce and one would
    // fail, so every send holds this lock until its transaction is in a block.
    mutable std::mutex sendMutex_;

    mutable std::mutex mutex_;                         // guards the fields below (background threads write them)
    std::string connection_ = "Not checked yet.";
    std::string lastHash_;
    std::string lastStatus_;
    std::deque<WhitelistJob> whitelistQueue_;
    bool whitelistRunning_ = false;
    std::string whitelistStatus_ = "Nothing to do.";
    std::vector<std::string> whitelistLog_;
};
