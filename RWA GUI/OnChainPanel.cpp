//
//  OnChainPanel.cpp
//  RWA GUI
//
#include "OnChainPanel.h"
#include "imgui.h"
#include <string>

namespace {
const ImVec4 GREEN(0.43f, 0.91f, 0.53f, 1.0f);
const ImVec4 RED  (1.00f, 0.48f, 0.48f, 1.0f);
const ImVec4 GREY (0.60f, 0.63f, 0.68f, 1.0f);
}

void drawOnChainSettings(OnChainBridge& bridge) {
    ImGui::SeparatorText("On-chain settlement (Sepolia)");

    if (!bridge.isConfigured()) {
        ImGui::TextColored(RED, "Not set up: %s", bridge.setupProblem().c_str());
        ImGui::TextWrapped("In Xcode: Product > Scheme > Edit Scheme > Run > Arguments > Environment Variables. "
                           "Add RWA_RPC_URL, RWA_PRIVATE_KEY, RWA_TOKEN_ADDRESS and RWA_WALLETS_CSV "
                           "(the full path to wallets.csv). Then run the app again.");
        return;
    }

    // ---- the switch ----
    bool on = bridge.enabled();
    if (ImGui::Checkbox("Settle approved transfers on Sepolia", &on))
        bridge.setEnabled(on);
    ImGui::TextColored(GREY, on ? "On: each approved transfer also moves MAPLE tokens on-chain."
                                : "Off: transfers update the ledger only (works offline).");

    ImGui::Text("Token: %s", bridge.tokenAddress().c_str());
    ImGui::SameLine();
    ImGui::TextLinkOpenURL("View token on Etherscan", bridge.tokenUrl().c_str());
    ImGui::Text("Wallets loaded: %zu", bridge.walletCount());

    // ---- connection check (runs in the background) ----
    ImGui::SeparatorText("Connection");
    if (ImGui::Button("Check connection"))
        bridge.checkConnectionAsync();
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
