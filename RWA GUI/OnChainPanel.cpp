//
//  OnChainPanel.cpp
//  RWA GUI
//

#include "OnChainPanel.h"
#include "Whitelist.h"
#include "imgui.h"

namespace {

// Same pass / fail / muted colours as GuiTabs.cpp.
const ImVec4 GREEN(0.247f, 0.725f, 0.314f, 1.0f);   // #3FB950
const ImVec4 RED  (0.973f, 0.318f, 0.286f, 1.0f);   // #F85149
const ImVec4 GREY (0.541f, 0.561f, 0.596f, 1.0f);   // #8A8F98

} // namespace

void drawOnChainSettings(OnChainBridge& bridge, const HolderRegistry& registry, const Asset& asset,
                         const AssetBook& assets, const std::set<std::string>& allowed, Database& db) {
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
    if (ImGui::Checkbox("Use Sepolia for mints and transfers", &on)) {
        bridge.setEnabled(on);
        db.setSetting("onchain_enabled", on ? "1" : "0");   // remembered after a restart
    }
    ImGui::TextColored(on ? GREEN : GREY, on ? "On: mints and approved transfers also happen on-chain."
                                            : "Off: mints and transfers update the app only (works offline).");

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

    // ---- whitelisting: approved holders' wallets on every asset token ----
    ImGui::SeparatorText("Whitelisting");
    ImGui::TextWrapped("Each token only accepts approved wallets. Holders are approved when they are "
                       "KYC verified and in a permitted country - the same test as the compliance rules.");
    const std::vector<WhitelistJob> jobs = buildWhitelistJobs(registry, assets.assets(), allowed);
    if (ImGui::Button("Whitelist approved holders on every token"))
        bridge.whitelistAsync(jobs);        // already-approved wallets are skipped, so this is safe to repeat
    ImGui::SameLine();
    ImGui::TextColored(GREY, "%zu wallet/token pair(s)", jobs.size());
    ImGui::TextWrapped("%s", bridge.whitelistStatus().c_str());
    const std::vector<std::string> log = bridge.whitelistLog();
    for (auto it = log.rbegin(); it != log.rend(); ++it) {   // newest first
        const bool failed = it->find("FAILED") != std::string::npos || it->find("not sent") != std::string::npos;
        ImGui::TextColored(failed ? RED : GREY, "%s", it->c_str());
    }

    // ---- connection check (runs in the background) ----
    ImGui::SeparatorText("Connection");
    if (ImGui::Button("Check connection"))
        bridge.checkConnectionAsync(asset.contractAddress, asset.symbol);
    ImGui::TextWrapped("%s", bridge.connectionStatus().c_str());

    // ---- last transaction ----
    ImGui::SeparatorText("Last on-chain transfer or mint");
    std::string hash   = bridge.lastTxHash();
    std::string status = bridge.lastTxStatus();
    if (hash.empty() && status.empty()) {
        ImGui::TextColored(GREY, "None yet. Switch on-chain on, then mint or submit a transfer that passes every rule.");
        return;
    }
    bool confirmed = status.rfind("Confirmed", 0) == 0 || status.rfind("Minted", 0) == 0;
    bool failed    = status.find("failed") != std::string::npos || status.find("Reverted") != std::string::npos;
    ImGui::TextColored(confirmed ? GREEN : failed ? RED : GREY, "%s", status.c_str());
    if (hash.empty()) return;                          // still waiting: no transaction hash yet
    ImGui::TextUnformatted(hash.c_str());

    std::string url = bridge.txUrl(hash);
    ImGui::TextLinkOpenURL("Open on Etherscan", url.c_str());
    ImGui::SameLine();
    if (ImGui::SmallButton("Copy link"))
        ImGui::SetClipboardText(url.c_str());
}
