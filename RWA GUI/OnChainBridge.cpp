//
//  OnChainBridge.cpp
//  RWA GUI
//
//  How it works: we build the same `cast ...` command you typed in Terminal, run it
//  with popen() (which starts a program and lets us read what it prints), and check
//  the output. No extra C++ libraries are needed.
//
//  Note on the private key: it's handed to cast on the command line, which is fine for
//  a test network on your own Mac. A real platform keeps keys in a hardware security
//  module or an MPC custody service (Fireblocks, for example) and never in an app.
//
#include "OnChainBridge.h"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <thread>

namespace {

std::string env(const char* name) {
    const char* v = std::getenv(name);
    return v ? std::string(v) : std::string();
}

// Remove spaces and newlines from both ends.
std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    size_t b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

// Wrap a value in single quotes so the shell passes it to cast unchanged.
std::string q(const std::string& s) {
    std::string out = "'";
    for (char c : s) out += (c == '\'') ? std::string("'\\''") : std::string(1, c);
    return out + "'";
}

bool looksLikeTxHash(const std::string& s) {
    return s.size() == 66 && s[0] == '0' && s[1] == 'x';
}

// cast's errors are long; keep the useful part ("execution reverted: receiver not whitelisted").
std::string shortError(const std::string& out) {
    std::string t = trim(out);
    size_t r = t.find("execution reverted");
    if (r != std::string::npos) {
        size_t end = t.find(", data", r);
        return t.substr(r, end == std::string::npos ? std::string::npos : end - r);
    }
    if (t.size() > 160) t = t.substr(0, 160) + "...";
    return t.empty() ? "cast failed with no message" : t;
}

} // namespace

OnChainBridge::OnChainBridge() {
    rpc_         = env("RWA_RPC_URL");
    key_         = env("RWA_PRIVATE_KEY");
    token_       = env("RWA_TOKEN_ADDRESS");
    walletsPath_ = env("RWA_WALLETS_CSV");
    cast_        = env("RWA_CAST");
    if (cast_.empty()) cast_ = env("HOME") + "/.foundry/bin/cast";   // where foundryup installs it
    if (!walletsPath_.empty()) loadWallets(walletsPath_);
}

void OnChainBridge::loadWallets(const std::string& path) {
    std::ifstream file(path);
    std::string line;
    std::getline(file, line);                          // skip the header: id,name,wallet
    while (std::getline(file, line)) {
        // id,name,wallet  -> first field and last field
        size_t first = line.find(',');
        size_t last  = line.rfind(',');
        if (first == std::string::npos || last == first) continue;
        wallets_[trim(line.substr(0, first))] = trim(line.substr(last + 1));
    }
}

std::string OnChainBridge::setupProblem() const {
    if (rpc_.empty())     return "RWA_RPC_URL is not set.";
    if (key_.empty())     return "RWA_PRIVATE_KEY is not set.";
    if (token_.empty())   return "RWA_TOKEN_ADDRESS is not set.";
    if (walletsPath_.empty()) return "RWA_WALLETS_CSV is not set.";
    if (wallets_.empty()) return "No wallets loaded from " + walletsPath_ + " (check the path).";
    std::ifstream castFile(cast_);
    if (!castFile.good()) return "cast not found at " + cast_ + " (set RWA_CAST to its full path).";
    return "";
}

bool OnChainBridge::isConfigured() const { return setupProblem().empty(); }

std::string OnChainBridge::walletOf(const std::string& holderId) const {
    auto it = wallets_.find(holderId);
    return it == wallets_.end() ? "" : it->second;
}

std::string OnChainBridge::runCast(const std::string& args, bool& ok) const {
    std::string command = q(cast_) + " " + args + " 2>&1";   // 2>&1: capture errors too
    std::string output;
    FILE* pipe = popen(command.c_str(), "r");
    if (!pipe) { ok = false; return "could not start cast"; }
    std::array<char, 512> buffer{};
    while (fgets(buffer.data(), static_cast<int>(buffer.size()), pipe)) output += buffer.data();
    int status = pclose(pipe);
    ok = (status == 0);
    return output;
}

ChainResult OnChainBridge::sendForcedTransfer(const std::string& fromId, const std::string& toId, uint64_t amount) {
    ChainResult result;
    if (!isConfigured()) { result.error = setupProblem(); return result; }

    std::string fromWallet = walletOf(fromId);
    std::string toWallet   = walletOf(toId);
    if (fromWallet.empty()) { result.error = fromId + " has no wallet in wallets.csv"; return result; }
    if (toWallet.empty())   { result.error = toId + " has no wallet in wallets.csv";   return result; }

    // cast send --async: simulate, sign, broadcast, print the hash, don't wait for mining.
    std::string args = "send " + q(token_) + " " + q("forcedTransfer(address,address,uint256)") + " " +
                       q(fromWallet) + " " + q(toWallet) + " " + std::to_string(amount) +
                       " --async --rpc-url " + q(rpc_) + " --private-key " + q(key_);
    bool ok = false;
    std::string out = trim(runCast(args, ok));

    // The hash is the last line cast printed.
    std::string lastLine = out.substr(out.find_last_of('\n') == std::string::npos ? 0 : out.find_last_of('\n') + 1);
    if (!ok || !looksLikeTxHash(lastLine)) {
        result.error = shortError(out);
        return result;
    }
    result.ok = true;
    result.txHash = lastLine;
    watchReceiptAsync(result.txHash);
    return result;
}

void OnChainBridge::watchReceiptAsync(const std::string& hash) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        lastHash_   = hash;
        lastStatus_ = "Waiting for confirmation...";
    }
    // Background thread: `cast receipt` waits until the transaction is in a block.
    // The bridge is created once in main() and lives until the app quits.
    std::thread([this, hash]() {
        bool ok = false;
        std::string out = runCast("receipt " + q(hash) + " --rpc-url " + q(rpc_), ok);
        std::string status;
        if (!ok) {
            status = "Could not confirm: " + shortError(out);
        } else {
            // Pull "status" and "blockNumber" out of cast's receipt printout.
            std::istringstream lines(out);
            std::string line, block = "?", success = "?";
            while (std::getline(lines, line)) {
                std::istringstream words(line);
                std::string key, value;
                words >> key >> value;
                if (key == "blockNumber") block = value;
                if (key == "status")      success = value;
            }
            status = (success == "1") ? "Confirmed in block " + block
                                      : "Failed on-chain (status " + success + ")";
        }
        std::lock_guard<std::mutex> lock(mutex_);
        if (lastHash_ == hash) lastStatus_ = status;   // ignore if a newer tx replaced it
    }).detach();
}

void OnChainBridge::checkConnectionAsync() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        connection_ = "Checking...";
    }
    std::thread([this]() {
        std::string message;
        bool ok = false;
        std::string block = trim(runCast("block-number --rpc-url " + q(rpc_), ok));
        if (!ok) {
            message = "Cannot reach Sepolia: " + shortError(block);
        } else {
            std::string platform = trim(runCast("wallet address --private-key " + q(key_), ok));
            std::string eth = ok ? trim(runCast("balance " + q(platform) + " --ether --rpc-url " + q(rpc_), ok)) : "";
            std::string supply = trim(runCast("call " + q(token_) + " " + q("totalSupply()(uint256)") +
                                              " --rpc-url " + q(rpc_), ok));
            message = "Connected to Sepolia, block " + block +
                      "\nPlatform wallet " + platform + ": " + eth.substr(0, 8) + " ETH" +
                      "\nMAPLE supply on-chain: " + supply + " / 1600";
        }
        std::lock_guard<std::mutex> lock(mutex_);
        connection_ = message;
    }).detach();
}

std::string OnChainBridge::connectionStatus() const { std::lock_guard<std::mutex> l(mutex_); return connection_; }
std::string OnChainBridge::lastTxHash() const       { std::lock_guard<std::mutex> l(mutex_); return lastHash_; }
std::string OnChainBridge::lastTxStatus() const     { std::lock_guard<std::mutex> l(mutex_); return lastStatus_; }

std::string OnChainBridge::txUrl(const std::string& hash) const {
    return "https://sepolia.etherscan.io/tx/" + hash;
}
std::string OnChainBridge::tokenUrl() const {
    return "https://sepolia.etherscan.io/token/" + token_;
}
