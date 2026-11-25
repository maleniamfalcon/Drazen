//
//  OnChainPanel.h
//  RWA GUI
//
//  The "On-chain" tab: switch, connection check, whitelisting, last transaction + Etherscan link.
//  Separate file, like the Email panel: no existing tab changes.
//
#pragma once
#include "OnChainBridge.h"
#include "HolderRegistry.h"
#include "Asset.h"
#include <set>
#include <string>

// asset is the active asset: its token contract is the one transfers move on-chain.
// assets + allowed (the permitted jurisdictions) are for the "Whitelist approved holders" button.
void drawOnChainSettings(OnChainBridge& bridge, const HolderRegistry& registry, const Asset& asset,
                         const AssetBook& assets, const std::set<std::string>& allowed);
