//
//  OnChainPanel.h
//  RWA GUI
//
//  The "On-chain" tab: switch, connection check, last transaction + Etherscan link.
//  Separate file, like the Email panel: no existing tab changes.
//
#pragma once
#include "OnChainBridge.h"
#include "HolderRegistry.h"
#include "Asset.h"

// registry is only read, to count how many holders have a wallet address.
// asset is the active asset: its token contract is the one transfers move on-chain.
void drawOnChainSettings(OnChainBridge& bridge, const HolderRegistry& registry, const Asset& asset);
