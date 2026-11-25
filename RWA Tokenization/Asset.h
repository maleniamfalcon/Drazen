//
//  Asset.h
//  RWA Tokenization
//
//  An Asset is one real-world thing being tokenized (a house, a gold bar, a painting...).
//  AssetBook keeps every asset together with its OWN ledger, so each asset has its own
//  balances and supply: minting gold never changes anyone's property tokens.
//
//  Header-only (everything is inline), so no target needs an extra .cpp file.
//
#pragma once
#include "common.h"
#include "HolderRegistry.h"
#include "Ledger.h"
#include <map>
#include <string>
#include <vector>

enum class AssetType { Property, Commodity, Art, Bond, Other };

// Every type, in the order the GUI's dropdown shows them.
inline const std::vector<AssetType>& allAssetTypes() {
    static const std::vector<AssetType> types = {
        AssetType::Property, AssetType::Commodity, AssetType::Art, AssetType::Bond, AssetType::Other};
    return types;
}

// How the type is stored in the database (asset.asset_type).
inline std::string toString(AssetType t) {
    switch (t) {
        case AssetType::Property:  return "PROPERTY";
        case AssetType::Commodity: return "COMMODITY";
        case AssetType::Art:       return "ART";
        case AssetType::Bond:      return "BOND";
        case AssetType::Other:     return "OTHER";
    }
    return "OTHER";
}

// "PROPERTY" -> AssetType::Property. Anything unknown becomes Other.
inline AssetType assetTypeFromString(const std::string& s) {
    for (AssetType t : allAssetTypes())
        if (toString(t) == s) return t;
    return AssetType::Other;
}

// How the type reads on screen, e.g. "Real estate".
inline std::string displayName(AssetType t) {
    switch (t) {
        case AssetType::Property:  return "Real estate";
        case AssetType::Commodity: return "Commodity";
        case AssetType::Art:       return "Art";
        case AssetType::Bond:      return "Bond";
        case AssetType::Other:     return "Other";
    }
    return "Other";
}

struct Asset {
    std::string id;                 // e.g. "MAPLE1427" (primary key in the asset table)
    std::string name;               // e.g. "1427 Maple St, Tulsa OK"
    std::string symbol;             // e.g. "MAPLE"
    AssetType   type = AssetType::Property;
    uint64_t    maxSupply  = 0;     // tokens that can ever exist
    uint64_t    priceCents = 0;     // price of one token, in cents
    std::string contractAddress;    // token contract on Sepolia; "" = off-chain only

    uint64_t valuationCents() const { return maxSupply * priceCents; }
};

class AssetBook {
public:
    // Like the Ledger, the book only reads the registry: it must outlive the book.
    explicit AssetBook(const HolderRegistry& registry) : registry_(registry) {}

    // Adds an asset with an empty ledger and opens an account in it for every registered holder.
    // False if the ID or symbol is empty or already used, or the supply is 0.
    bool add(const Asset& asset) {
        if (asset.id.empty() || asset.symbol.empty() || asset.maxSupply == 0) return false;
        for (const Asset& a : assets_)
            if (a.id == asset.id || a.symbol == asset.symbol) return false;

        assets_.push_back(asset);
        // emplace builds the Ledger in place: it can't be copied (it holds a reference).
        Ledger& book = ledgers_.emplace(std::piecewise_construct, std::forward_as_tuple(asset.id),
                                        std::forward_as_tuple(registry_, asset.maxSupply)).first->second;
        for (const auto& entry : registry_.getHolders()) book.openAccount(entry.first);
        return true;
    }

    // A new holder needs an account in every asset's ledger.
    void openAccountEverywhere(const std::string& holderId) {
        for (auto& entry : ledgers_) entry.second.openAccount(holderId);
    }

    const std::vector<Asset>& assets() const { return assets_; }
    bool empty() const { return assets_.empty(); }

    const Asset* find(const std::string& id) const {
        for (const Asset& a : assets_)
            if (a.id == id) return &a;
        return nullptr;
    }

    // nullptr if there's no asset with that ID. The pointer stays valid: std::map never moves its values.
    Ledger* ledger(const std::string& assetId) {
        auto it = ledgers_.find(assetId);
        return it == ledgers_.end() ? nullptr : &it->second;
    }

private:
    const HolderRegistry& registry_;
    std::vector<Asset> assets_;                  // in the order they were added
    std::map<std::string, Ledger> ledgers_;      // asset ID -> that asset's ledger
};
