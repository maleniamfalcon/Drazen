//
//  OnChainPanel.h
//  RWA GUI
//
//  The "On-chain" tab: switch, connection check, last transaction + Etherscan link.
//  Separate file, like the Email panel: no existing tab changes.
//
#pragma once
#include "OnChainBridge.h"

// Call inside a tab:  if (ImGui::BeginTabItem("On-chain")) { drawOnChainSettings(bridge); ImGui::EndTabItem(); }
void drawOnChainSettings(OnChainBridge& bridge);
