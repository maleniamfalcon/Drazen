//
//  OnChainBridge.h
//  RWA GUI
//
//  The only class that talks to the blockchain. It runs Foundry's `cast` command
//  (the same one you used in Terminal) and reads back what it prints.
//
//  Settings come from environment variables, set in Xcode:
//  Product > Scheme > Edit Scheme > Run > Arguments > Environment Variables
//      RWA_RPC_URL        your Alchemy Sepolia URL          (same as SEPOLIA_RPC_URL in .env)
//      RWA_PRIVATE_KEY    the platform wallet's private key (same as PRIVATE_KEY in .env)
//      RWA_TOKEN_ADDRESS  0x34EF485575017C9c191aA45D1628A4378855d1F3
//      RWA_WALLETS_CSV    full path to wallets.csv, e.g. /Users/you/RWATOK/chain/rwa-token/wallets.csv
//      RWA_CAST           (optional) full path to cast; default ~/.foundry/bin/cast
//
#pragma once
#include <cstdint>
#include <map>
#include <mutex>
#include <string>

// What happened when we asked the chain to move tokens.
struct ChainResult {
    bool ok = false;
    std::string txHash;   // 0x... (66 characters) when ok
    std::string error;    // why it failed, when not ok
};

class OnChainBridge {
public:
    OnChainBridge();                                   // reads the environment variables and wallets.csv

    bool isConfigured() const;                         // all settings present and wallets loaded
    std::string setupProblem() const;                  // what's missing, in plain words ("" if nothing)

    void setEnabled(bool on) { enabled_ = on; }
    bool enabled() const { return enabled_; }

    std::string walletOf(const std::string& holderId) const;   // "" if the holder has no wallet
    size_t walletCount() const { return wallets_.size(); }

    // Moves tokens on Sepolia with the contract's forcedTransfer. Takes 1-3 seconds:
    // cast first simulates the transaction (so a transfer the contract would refuse
    // fails right away, before anything is sent), then broadcasts it and returns the hash.
    // Confirmation then happens in the background (see lastTxStatus()).
    ChainResult sendForcedTransfer(const std::string& fromId, const std::string& toId, uint64_t amount);

    // Button "Check connection": block number + platform wallet ETH, in the background.
    void checkConnectionAsync();
    std::string connectionStatus() const;

    // The most recent on-chain transfer, for the panel.
    std::string lastTxHash() const;
    std::string lastTxStatus() const;                  // "Waiting for confirmation...", "Confirmed in block ...", "Failed ..."

    std::string txUrl(const std::string& hash) const;  // Etherscan page for a transaction
    std::string tokenUrl() const;                      // Etherscan page for the token
    const std::string& tokenAddress() const { return token_; }

private:
    // Runs `cast <args>` and returns everything it printed. 'ok' is false if cast failed.
    std::string runCast(const std::string& args, bool& ok) const;
    void loadWallets(const std::string& path);
    void watchReceiptAsync(const std::string& hash);   // background: wait until the tx is mined

    std::string rpc_, key_, token_, cast_, walletsPath_;
    std::map<std::string, std::string> wallets_;       // holder ID -> wallet address
    bool enabled_ = false;

    mutable std::mutex mutex_;                         // guards the three fields below (background threads write them)
    std::string connection_ = "Not checked yet.";
    std::string lastHash_;
    std::string lastStatus_;
};
