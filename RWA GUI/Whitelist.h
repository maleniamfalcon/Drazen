//
//  Whitelist.h
//  RWA GUI
//
//  Who gets approved on-chain, and the list of whitelist requests to send.
//  Every asset token only lets whitelisted wallets hold or receive tokens, so a holder
//  needs approving on each token before on-chain mints and transfers can reach them.
//
//  Header-only (everything is inline), so the test target can check it too.
//
#pragma once
#include "Asset.h"
#include "HolderRegistry.h"
#include "OnChainBridge.h"
#include <set>
#include <string>
#include <vector>

// Should this holder be approved on-chain? The same test as the C++ KYC and Jurisdiction
// rules, so the contract only ever lets in holders the engine itself would approve.
// (Lock-ups are temporary, so they're left to the engine.)
inline bool approvedForChain(const Holder& h, const std::set<std::string>& allowedJurisdictions) {
    return h.KYCVerified && allowedJurisdictions.count(h.jurisdictionCode) > 0;
}

// A request for every approved holder with a wallet, on every asset that has a token.
// holderId / assetId narrow it to one holder or one asset ("" = all of them).
inline std::vector<WhitelistJob> buildWhitelistJobs(const HolderRegistry& registry, const std::vector<Asset>& assets,
                                                    const std::set<std::string>& allowedJurisdictions,
                                                    const std::string& holderId = "", const std::string& assetId = "") {
    std::vector<WhitelistJob> jobs;
    for (const Asset& a : assets) {
        if (a.contractAddress.empty() || (!assetId.empty() && a.id != assetId)) continue;
        for (const auto& [id, h] : registry.getHolders()) {
            if (!holderId.empty() && id != holderId) continue;
            if (h.wallet.empty() || !approvedForChain(h, allowedJurisdictions)) continue;
            jobs.push_back({id, h.wallet, a.symbol, a.contractAddress});
        }
    }
    return jobs;
}
