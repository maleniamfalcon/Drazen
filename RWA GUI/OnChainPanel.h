//
//  OnChainPanel.h
//  RWA GUI
//
//  The On-Chain page: the switch, the active token, whitelisting, a connection check,
//  and the last transaction with its Etherscan link.
//

#pragma once
#include "Asset.h"
#include "Database.h"
#include "HolderRegistry.h"
#include "OnChainBridge.h"
#include <set>

// asset is the active asset: its token contract is the one transfers move on-chain.
// assets + allowed (the permitted jurisdictions) are for the "Whitelist approved holders" button.
// db saves the On-chain switch, so it's still on (or off) after a restart.
void drawOnChainSettings(OnChainBridge& bridge, const HolderRegistry& registry, const Asset& asset,
                         const AssetBook& assets, const std::set<std::string>& allowed, Database& db);
