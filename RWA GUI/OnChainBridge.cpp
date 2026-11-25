//
//  OnChainBridge.cpp
//  RWA GUI
//
//  How it works: we build the same `cast ...` command you typed in Terminal, run it
//  with popen() (which starts a program and lets us read what it prints), and check
//  the output. No extra C++ libraries are needed.
//
//  Note on the signing key: cast reads it from an encrypted Foundry keystore, so the raw
//  key never appears on a command line. A real platform keeps keys in a hardware security
//  module or an MPC custody service (Fireblocks, for example) and never in an app.
//
#include "OnChainBridge.h"
#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <thread>

namespace {

// A wallet address is "0x" followed by 40 hex characters.
bool looksLikeAddress(const std::string& s) {
    if (s.size() != 42 || s[0] != '0' || (s[1] != 'x' && s[1] != 'X')) return false;
    return std::all_of(s.begin() + 2, s.end(), [](unsigned char c) { return std::isxdigit(c); });
}

// 0x000...000 is the chain's "nothing here" address, never a real token or wallet.
bool isZeroAddress(const std::string& s) {
    return s.size() > 2 && std::all_of(s.begin() + 2, s.end(), [](char c) { return c == '0'; });
}

// Pulls "status" and "blockNumber" out of `cast receipt` output.
void parseReceipt(const std::string& out, std::string& status, std::string& block) {
    std::istringstream lines(out);
    std::string line;
    status = block = "?";
    while (std::getline(lines, line)) {
        std::istringstream words(line);
        std::string key, value;
        words >> key >> value;
        if (key == "blockNumber") block = value;
        if (key == "status")      status = value;
    }
}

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
    rpc_          = env("RWA_RPC_URL");
    account_      = env("RWA_KEYSTORE_ACCOUNT");          // e.g. rwa-platform
    passwordFile_ = env("RWA_KEYSTORE_PASSWORD_FILE");    // e.g. ~/.foundry/rwa-platform.pass
    factory_      = env("RWA_FACTORY_ADDRESS");           // deployed once; creates a token per asset
    cast_        = env("RWA_CAST");
    if (cast_.empty()) cast_ = env("HOME") + "/.foundry/bin/cast";   // where foundryup installs it
    // cast reads ETH_RPC_URL itself, and child processes inherit our environment,
    // so the Alchemy key never appears on a command line.
    if (!rpc_.empty()) setenv("ETH_RPC_URL", rpc_.c_str(), 1);
}

std::string OnChainBridge::setupProblem() const {
    if (rpc_.empty())          return "RWA_RPC_URL is not set.";
    if (account_.empty())      return "RWA_KEYSTORE_ACCOUNT is not set.";
    if (passwordFile_.empty()) return "RWA_KEYSTORE_PASSWORD_FILE is not set.";
    std::ifstream castFile(cast_);
    if (!castFile.good()) return "cast not found at " + cast_ + " (set RWA_CAST to its full path).";
    return "";
}

bool OnChainBridge::isConfigured() const { return setupProblem().empty(); }

// The raw key never appears in a command line, so `ps` can't show it.
std::string OnChainBridge::signerArgs() const {
    return " --account " + q(account_) + " --password-file " + q(passwordFile_);
}

std::string OnChainBridge::factoryProblem() const {
    if (!isConfigured()) return setupProblem();
    if (factory_.empty()) return "RWA_FACTORY_ADDRESS is not set (deploy the factory first).";
    if (!looksLikeAddress(factory_)) return "RWA_FACTORY_ADDRESS is not a valid address.";
    return "";
}

ChainResult OnChainBridge::createAssetToken(const std::string& name, const std::string& symbol,
                                            uint64_t maxSupply) const {
    ChainResult result;
    result.error = factoryProblem();
    if (!result.error.empty()) return result;

    // 1. Create the token. Without --async, cast send waits for the block and prints the receipt.
    std::string args = "send " + q(factory_) + " " + q("createAssetToken(string,string,uint256)") + " " +
                       q(name) + " " + q(symbol) + " " + std::to_string(maxSupply) + signerArgs();
    bool ok = false;
    std::string out = runCast(args, ok);
    std::string status, block;
    parseReceipt(out, status, block);
    if (!ok || status != "1") {
        result.error = ok ? "Reverted on-chain (status " + status + ")" : shortError(out);
        return result;
    }

    // 2. Ask the factory which address it gave this symbol. The RPC provider spreads requests over
    //    several servers, and one that hasn't seen the new block yet answers 0x000...000
    //    ("no token"). So keep asking, every 2 seconds for up to 20 seconds, until it's real.
    std::string address;
    for (int attempt = 0; attempt < 10; attempt++) {
        address = trim(runCast("call " + q(factory_) + " " + q("tokenOf(string)(address)") + " " + q(symbol), ok));
        if (ok && looksLikeAddress(address) && !isZeroAddress(address)) break;
        std::this_thread::sleep_for(std::chrono::seconds(2));
    }
    if (!ok || !looksLikeAddress(address) || isZeroAddress(address)) {
        result.error = "Token created in block " + block + ", but its address couldn't be read yet. "
                       "Run: cast call " + factory_ + " \"tokenOf(string)(address)\" " + symbol +
                       " - then add the asset with that contract.";
        return result;
    }
    result.ok = true;
    result.tokenAddress = address;
    return result;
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

ChainResult OnChainBridge::sendForcedTransfer(const std::string& token, const std::string& fromWallet,
                                              const std::string& toWallet, uint64_t amount) {
    ChainResult result;
    if (!isConfigured()) { result.error = setupProblem(); return result; }
    if (!looksLikeAddress(token) || isZeroAddress(token)) {
        result.error = "Invalid token contract address (expected 0x followed by 40 hex characters)";
        return result;
    }
    if (!looksLikeAddress(fromWallet) || !looksLikeAddress(toWallet)) {
        result.error = "Invalid wallet address (expected 0x followed by 40 hex characters)";
        return result;
    }

    // cast send --async prints the hash right away; cast receipt below waits for the block.
    std::string args = "send " + q(token) + " " + q("forcedTransfer(address,address,uint256)") + " " +
                       q(fromWallet) + " " + q(toWallet) + " " + std::to_string(amount) +
                       " --async" + signerArgs();
    bool ok = false;
    std::string out = trim(runCast(args, ok));

    // The hash is the last line cast printed.
    std::string lastLine = out.substr(out.find_last_of('\n') == std::string::npos ? 0 : out.find_last_of('\n') + 1);
    if (!ok || !looksLikeTxHash(lastLine)) {
        result.error = shortError(out);
        return result;
    }
    result.txHash = lastLine;
    setLastTx(result.txHash, "Waiting for confirmation...");

    // `cast receipt` blocks until the transaction is in a block (about 12 s on Sepolia).
    std::string receipt = runCast("receipt " + q(result.txHash), ok);
    std::string status, block;
    parseReceipt(receipt, status, block);
    result.ok = ok && status == "1";
    if (!ok)                result.error = "Could not confirm: " + shortError(receipt);
    else if (status != "1") result.error = "Reverted on-chain (status " + status + ")";
    setLastTx(result.txHash, result.ok ? "Confirmed in block " + block : result.error);
    return result;
}

void OnChainBridge::setLastTx(const std::string& hash, const std::string& status) {
    std::lock_guard<std::mutex> lock(mutex_);
    lastHash_   = hash;
    lastStatus_ = status;
}

void OnChainBridge::checkConnectionAsync(const std::string& token, const std::string& symbol) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        connection_ = "Checking...";
    }
    // token and symbol are copied into the thread: the caller's strings may change meanwhile.
    std::thread([this, token, symbol]() {
        std::string message;
        bool ok = false;
        std::string block = trim(runCast("block-number", ok));
        if (!ok) {
            message = "Cannot reach Sepolia: " + shortError(block);
        } else {
            std::string platform = trim(runCast("wallet address" + signerArgs(), ok));
            std::string eth = ok ? trim(runCast("balance " + q(platform) + " --ether", ok)) : "";
            message = "Connected to Sepolia, block " + block +
                      "\nPlatform wallet " + platform + ": " + eth.substr(0, 8) + " ETH";
            if (!token.empty()) {
                std::string supply = trim(runCast("call " + q(token) + " " + q("totalSupply()(uint256)"), ok));
                message += "\n" + symbol + " supply on-chain: " + (ok ? supply : shortError(supply));
            }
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
std::string OnChainBridge::tokenUrl(const std::string& token) const {
    return "https://sepolia.etherscan.io/token/" + token;
}
