//
//  OnChainPanel.cpp
//  RWA GUI
//
#include "OnChainPanel.h"
#include "imgui.h"
#include <string>

namespace {
// Same pass / fail / muted colours as GuiTabs.cpp.
const ImVec4 GREEN(0.247f, 0.725f, 0.314f, 1.0f);   // #3FB950
const ImVec4 RED  (0.973f, 0.318f, 0.286f, 1.0f);   // #F85149
const ImVec4 GREY (0.541f, 0.561f, 0.596f, 1.0f);   // #8A8F98
}

void drawOnChainSettings(OnChainBridge& bridge, const HolderRegistry& registry, const Asset& asset) {
    ImGui::SeparatorText("On-chain settlement (Sepolia)");

    if (!bridge.isConfigured()) {
        ImGui::TextColored(RED, "Not set up: %s", bridge.setupProblem().c_str());
        ImGui::TextWrapped("In Xcode: Product > Scheme > Edit Scheme > Run > Arguments > Environment Variables. "
                           "Add RWA_RPC_URL, RWA_KEYSTORE_ACCOUNT and RWA_KEYSTORE_PASSWORD_FILE. "
                           "Then run the app again.");
        return;
    }

    // ---- the switch ----
    bool on = bridge.enabled();
    if (ImGui::Checkbox("Settle approved transfers on Sepolia", &on))
        bridge.setEnabled(on);
    ImGui::TextColored(GREY, on ? "On: each approved transfer also moves tokens on-chain."
                                : "Off: transfers update the ledger only (works offline).");

    // ---- the active asset's token contract ----
    if (asset.contractAddress.empty()) {
        ImGui::TextColored(RED, "%s has no token contract.", asset.symbol.c_str());
        ImGui::TextColored(GREY, "While on-chain is on, %s transfers are rejected. Add a contract on the Assets page.",
                           asset.symbol.c_str());
    } else {
        ImGui::Text("%s token: %s", asset.symbol.c_str(), asset.contractAddress.c_str());
        ImGui::SameLine();
        ImGui::TextLinkOpenURL("View on Etherscan", bridge.tokenUrl(asset.contractAddress).c_str());
    }

    size_t withWallet = 0;
    for (const auto& [id, h] : registry.getHolders())
        if (!h.wallet.empty()) withWallet++;
    ImGui::Text("Holders with a wallet: %zu of %zu", withWallet, registry.size());

    // ---- connection check (runs in the background) ----
    ImGui::SeparatorText("Connection");
    if (ImGui::Button("Check connection"))
        bridge.checkConnectionAsync(asset.contractAddress, asset.symbol);
    ImGui::TextWrapped("%s", bridge.connectionStatus().c_str());

    // ---- last transaction ----
    ImGui::SeparatorText("Last on-chain transfer");
    std::string hash = bridge.lastTxHash();
    if (hash.empty()) {
        ImGui::TextColored(GREY, "None yet. Switch on-chain on, then submit a transfer that passes every rule.");
        return;
    }
    std::string status = bridge.lastTxStatus();
    bool confirmed = status.rfind("Confirmed", 0) == 0;
    ImGui::TextColored(confirmed ? GREEN : GREY, "%s", status.c_str());
    ImGui::TextUnformatted(hash.c_str());

    std::string url = bridge.txUrl(hash);
    ImGui::TextLinkOpenURL("Open on Etherscan", url.c_str());
    ImGui::SameLine();
    if (ImGui::SmallButton("Copy link"))
        ImGui::SetClipboardText(url.c_str());
}
