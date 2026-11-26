//
//  GuiTabs.cpp
//  RWA GUI
//
//  HOW TO READ THIS FILE
//  - Every draw...() function runs about 60 times a second. It redraws its part
//    of the window from scratch each time.
//  - ImGui::Button(...) draws a button AND returns true on the frame it was
//    clicked, so the code inside   if (ImGui::Button(...)) { ... }   runs once per click.
//  - Anything the user types or picks is kept in a 'static' variable, so it
//    survives from one frame to the next.
//  - The engine (registry, ledger, coordinator, audit) is NOT created here.
//    main.cpp creates it once, before the loop, and passes it in by reference.
//
#include "GuiTabs.h"
#include "Whitelist.h"
#include "imgui.h"
#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cstdio>
#include <ctime>
#include <iomanip>
#include <map>
#include <random>
#include <sstream>
#include <string>
#include <vector>

namespace {

//
// Palette: neutral greys, ONE blue accent, and green / red only for pass / fail.
// Each value is (red, green, blue, alpha), 0..1.  Hex shown for reference.
//
const ImVec4 BG             (0.071f, 0.078f, 0.094f, 1.0f);   // #121418  page background
const ImVec4 SURFACE        (0.110f, 0.122f, 0.149f, 1.0f);   // #1C1F26  cards, nav bar, popups
const ImVec4 INPUT          (0.145f, 0.161f, 0.192f, 1.0f);   // #252931  text boxes, combos
const ImVec4 BORDER         (0.165f, 0.180f, 0.216f, 1.0f);   // #2A2E37  borders, separators

const ImVec4 ACCENT         (0.298f, 0.553f, 0.965f, 1.0f);   // #4C8DF6  buttons, selection, IDs
const ImVec4 ACCENT_HOVER   (0.400f, 0.627f, 0.976f, 1.0f);   // #66A0F9
const ImVec4 ACCENT_PRESSED (0.231f, 0.471f, 0.871f, 1.0f);   // #3B78DE

const ImVec4 TEXT           (0.902f, 0.910f, 0.922f, 1.0f);   // #E6E8EB
const ImVec4 WHITE          (1.0f, 1.0f, 1.0f, 1.0f);
const ImVec4 GREY           (0.541f, 0.561f, 0.596f, 1.0f);   // #8A8F98  secondary text

const ImVec4 GREEN          (0.247f, 0.725f, 0.314f, 1.0f);   // #3FB950  pass / settled
const ImVec4 RED            (0.973f, 0.318f, 0.286f, 1.0f);   // #F85149  fail / rejected

// Fonts (null = fall back to ImGui's built-in font).
ImFont* g_fontRegular = nullptr;
ImFont* g_fontBold    = nullptr;

// Navigation pages, in nav-bar order (main.cpp's switch uses the same numbers).
const char* const PAGE_NAMES[] = {"Holders", "Mint", "Transfer", "Audit", "Reports", "On-Chain", "Assets"};
const int         PAGE_COUNT   = 7;

// ---------------------------------------------------------------------------
// Rules shared by every asset. Supply and price come from the active Asset.
// ---------------------------------------------------------------------------

const uint64_t CAP_BPS         = 2500;   // 25% ownership cap (same as OwnershipCapRule in main.cpp)
const long     SECONDS_PER_DAY = 86400;

// Shared table look: soft horizontal lines, striped rows, padding at the edges.
const ImGuiTableFlags TABLE_FLAGS = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH |
                                    ImGuiTableFlags_PadOuterX;

// ---------------------------------------------------------------------------
// AuditEntry field names — the ONLY place this file touches them,
// so renaming a field means changing it here and nothing else.
// ---------------------------------------------------------------------------
const std::string& entryHolder(const AuditEntry& e) { return e.id; }
const std::string& entryEvent (const AuditEntry& e) { return e.event; }
bool               entryPassed(const AuditEntry& e) { return e.passed; }
const std::string& entryReason(const AuditEntry& e) { return e.reason; }
std::time_t        entryTime  (const AuditEntry& e) { return e.timestamp; }

// ---------------------------------------------------------------------------
// Counters the Transfer tab adds to, and the status strip and Reports read.
// ---------------------------------------------------------------------------

int g_settled  = 0;
int g_rejected = 0;

// ---------------------------------------------------------------------------
// Small helpers
// ---------------------------------------------------------------------------

// 175000 cents into "$1,750.00"
std::string money(uint64_t cents) {
    std::string whole = std::to_string(cents / 100);
    for (int i = static_cast<int>(whole.size()) - 3; i > 0; i -= 3) whole.insert(i, ",");
    std::ostringstream out;
    out << "$" << whole << "." << std::setw(2) << std::setfill('0') << cents % 100;
    return out.str();
}

// 400 of 1600 tokens -> "25.00%"   (basis points: integer maths only, no double)
std::string ownershipPercent(uint64_t balance, uint64_t maxSupply) {
    uint64_t bps = maxSupply == 0 ? 0 : balance * 10000 / maxSupply;
    std::ostringstream out;
    out << bps / 100 << "." << std::setw(2) << std::setfill('0') << bps % 100 << "%";
    return out.str();
}

// Sum of every holder's balance. By the ledger's invariant this equals total minted.
uint64_t sumOfBalances(HolderRegistry& registry, Ledger& book) {
    uint64_t sum = 0;
    for (const auto& entry : registry.getHolders()) sum += book.getBalance(entry.first);
    return sum;
}

// ---------------------------------------------------------------------------
// Styling helpers (cards, labels, badges, buttons)
// ---------------------------------------------------------------------------

ImU32  col(const ImVec4& c)                 { return ImGui::GetColorU32(c); }
ImVec4 withAlpha(ImVec4 c, float alpha)     { c.w = alpha; return c; }

// Text in the bold font at a given size.
void boldText(const char* text, float size, const ImVec4& color = TEXT) {
    ImGui::PushFont(g_fontBold, size);
    ImGui::TextColored(color, "%s", text);
    ImGui::PopFont();
}

// Small grey caption shown above a form field (website-style labels on top).
void fieldLabel(const char* text) {
    ImGui::PushFont(nullptr, 13.0f);
    ImGui::TextColored(GREY, "%s", text);
    ImGui::PopFont();
}

// Section heading inside a card: bold title and a thin line under it.
void heading(const char* text) {
    ImGui::Dummy(ImVec2(0, 4));
    boldText(text, 17.0f);
    ImGui::Separator();
    ImGui::Dummy(ImVec2(0, 2));
}

// Height for a card that fills the rest of the page, but never gets squashed too small.
float fillHeight() { return std::max(ImGui::GetContentRegionAvail().y, 460.0f); }

// A rounded grey panel. Always pair with endCard().
void beginCard(const char* id, ImVec2 size) {
    ImGui::PushStyleColor(ImGuiCol_ChildBg, SURFACE);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(24, 20));
    ImGui::BeginChild(id, size, ImGuiChildFlags_Borders);
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
}
void endCard() { ImGui::EndChild(); }

// Pill-shaped coloured label, e.g. PASS / FAIL, Verified / Pending.
void badge(const char* text, const ImVec4& color) {
    const ImVec2 pad(9, 2);
    ImGui::PushFont(g_fontBold, 12.0f);
    const ImVec2 ts = ImGui::CalcTextSize(text);
    const ImVec2 p  = ImGui::GetCursorScreenPos();
    const ImVec2 sz(ts.x + pad.x * 2, ts.y + pad.y * 2);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p, ImVec2(p.x + sz.x, p.y + sz.y), col(withAlpha(color, 0.16f)), sz.y * 0.5f);
    dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(), ImVec2(p.x + pad.x, p.y + pad.y), col(color), text);
    ImGui::Dummy(sz);
    ImGui::PopFont();
}

// Big full-width primary (accent blue) call-to-action button.
bool primaryButton(const char* label, float width = -FLT_MIN) {
    ImGui::PushFont(g_fontBold, 15.0f);
    bool clicked = ImGui::Button(label, ImVec2(width, 42));
    ImGui::PopFont();
    return clicked;
}

// Quiet grey secondary button.
bool secondaryButton(const char* label, ImVec2 size = ImVec2(0, 0)) {
    ImGui::PushStyleColor(ImGuiCol_Button,        INPUT);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, BORDER);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive,  SURFACE);
    bool clicked = ImGui::Button(label, size);
    ImGui::PopStyleColor(3);
    return clicked;
}

// Grey header row for tables.
void tableHeaders() {
    ImGui::PushStyleColor(ImGuiCol_Text, GREY);
    ImGui::TableHeadersRow();
    ImGui::PopStyleColor();
}

// "Key ............ value" line, value right-aligned to the card edge.
void keyValue(const char* key, const std::string& value, const ImVec4& valueColor = TEXT) {
    const float startX = ImGui::GetCursorPosX();
    const float avail  = ImGui::GetContentRegionAvail().x;
    ImGui::TextColored(GREY, "%s", key);
    ImGui::SameLine(startX + avail - ImGui::CalcTextSize(value.c_str()).x);
    ImGui::TextColored(valueColor, "%s", value.c_str());
}

// Thin rounded progress bar (accent on grey).
void slimBar(float fraction, const ImVec4& color = ACCENT, float height = 6) {
    fraction = std::clamp(fraction, 0.0f, 1.0f);
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float  w = ImGui::GetContentRegionAvail().x;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p, ImVec2(p.x + w, p.y + height), col(INPUT), height * 0.5f);
    if (fraction > 0)
        dl->AddRectFilled(p, ImVec2(p.x + w * fraction, p.y + height), col(color), height * 0.5f);
    ImGui::Dummy(ImVec2(w, height));
}

// Wide coloured result banner, e.g. SETTLED  A0001 -> A0002 | 50 tokens
void statusBanner(bool ok, const std::string& text) {
    const ImVec4 c = ok ? GREEN : RED;
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float  w = ImGui::GetContentRegionAvail().x, h = 56;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), col(withAlpha(c, 0.10f)), 12);
    dl->AddRect(p, ImVec2(p.x + w, p.y + h), col(withAlpha(c, 0.5f)), 12);

    const char* word = ok ? "SETTLED" : "REJECTED";
    ImGui::PushFont(g_fontBold, 18.0f);
    const ImVec2 ws = ImGui::CalcTextSize(word);
    dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(), ImVec2(p.x + 20, p.y + (h - ws.y) * 0.5f), col(c), word);
    ImGui::PopFont();
    const ImVec2 ts = ImGui::CalcTextSize(text.c_str());
    dl->AddText(ImVec2(p.x + 20 + ws.x + 18, p.y + (h - ts.y) * 0.5f), col(TEXT), text.c_str());
    ImGui::Dummy(ImVec2(w, h));
}

// One of the key-number cards at the top of each page. progress < 0 = no bar.
void kpiCard(const char* id, const char* label, const std::string& value, const std::string& sub,
             float width, float progress = -1.0f) {
    beginCard(id, ImVec2(width, 112));
    fieldLabel(label);
    boldText(value.c_str(), 24.0f);
    if (progress >= 0) { ImGui::Dummy(ImVec2(0, 1)); slimBar(progress, ACCENT, 5); }
    else {
        ImGui::PushFont(nullptr, 13.0f);
        ImGui::TextColored(GREY, "%s", sub.c_str());
        ImGui::PopFont();
    }
    endCard();
}

// ---------------------------------------------------------------------------
// Form helpers
// ---------------------------------------------------------------------------

// Fills two lists from the registry: the IDs, and labels like "A0001 - Aisha Rahman (350)".
void holderLists(HolderRegistry& registry, Ledger& book,
                 std::vector<std::string>& ids, std::vector<std::string>& labels) {
    ids.clear();
    labels.clear();
    for (const auto& entry : registry.getHolders()) {
        ids.push_back(entry.first);
        labels.push_back(entry.first + " - " + entry.second.name +
                         "  (" + std::to_string(book.getBalance(entry.first)) + ")");
    }
}

// A dropdown of holders. 'selected' is the position in the list (0 = first).
void holderCombo(const char* label, const std::vector<std::string>& labels, int& selected) {
    fieldLabel(label);
    if (labels.empty()) {
        ImGui::TextColored(GREY, "No holders yet (register some on the Holders page)");
        return;
    }
    if (selected >= static_cast<int>(labels.size())) selected = 0;
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::BeginCombo((std::string("##") + label).c_str(), labels[selected].c_str())) {
        for (int i = 0; i < static_cast<int>(labels.size()); i++) {
            bool isSelected = (i == selected);
            if (ImGui::Selectable(labels[i].c_str(), isSelected)) selected = i;
            if (isSelected) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
}

// Case-insensitive "does text contain filter?" used by the country search box.
bool containsIgnoreCase(const std::string& text, const char* filter) {
    std::string a = text, b = filter;
    for (char& c : a) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    for (char& c : b) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return a.find(b) != std::string::npos;
}

// Searchable dropdown over the jurisdiction table. Writes the picked row into countryIndex.
void drawCountryPicker(const std::vector<JurisdictionInfo>& countries, int& countryIndex) {
    static char search[64] = "";

    fieldLabel("Country");
    if (countries.empty()) {
        ImGui::TextColored(RED, "No countries loaded - check the database.");
        return;
    }
    if (countryIndex < 0 || countryIndex >= static_cast<int>(countries.size())) countryIndex = 0;

    const JurisdictionInfo& picked = countries[countryIndex];
    std::string preview = picked.name + " (" + picked.code + ")";

    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::BeginCombo("##country", preview.c_str())) {
        // Focus the search box when the dropdown first opens so you can type straight away.
        if (ImGui::IsWindowAppearing()) {
            ImGui::SetKeyboardFocusHere();
            search[0] = '\0';
        }
        ImGui::SetNextItemWidth(-FLT_MIN);
        ImGui::InputTextWithHint("##search", "Search name or code...", search, sizeof(search));

        for (int i = 0; i < static_cast<int>(countries.size()); ++i) {
            const JurisdictionInfo& j = countries[i];
            if (search[0] != '\0' && !containsIgnoreCase(j.name, search) && !containsIgnoreCase(j.code, search))
                continue;

            std::string label = j.name + " (" + j.code + ")";
            if (!j.permitted) label += "  [restricted]";

            // Grey out restricted countries; they can still be picked (the rule will block transfers).
            if (!j.permitted) ImGui::PushStyleColor(ImGuiCol_Text, GREY);
            bool selected = (i == countryIndex);
            if (ImGui::Selectable(label.c_str(), selected)) countryIndex = i;
            if (selected) ImGui::SetItemDefaultFocus();
            if (!j.permitted) ImGui::PopStyleColor();
        }
        ImGui::EndCombo();
    }
}

// ---------------------------------------------------------------------------
// Email verification + receipts
// ---------------------------------------------------------------------------

const long CODE_LIFETIME_SECONDS = 10 * 60;   // a code works for 10 minutes
const int  CODE_ATTEMPTS         = 5;         // wrong guesses allowed before a new code is needed

// One email address being confirmed with a 6-digit code.
struct EmailCheck {
    std::string pendingEmail;      // address the current code was sent to
    std::string code;              // the 6 digits we expect back ("" = no code out)
    std::time_t expires = 0;
    int         attemptsLeft = 0;
    char        codeInput[8] = ""; // what the user typed
    std::string verifiedEmail;     // set once the right code is entered
    std::string status;            // last message shown under the fields
};

// Rough "name@domain.tld" check, so we don't send codes to obvious typos.
bool looksLikeEmail(const std::string& s) {
    const size_t at = s.find('@');
    if (at == std::string::npos || at == 0 || s.find('@', at + 1) != std::string::npos) return false;
    const size_t dot = s.find('.', at + 2);
    if (dot == std::string::npos || dot + 1 >= s.size()) return false;
    for (char c : s)
        if (std::isspace(static_cast<unsigned char>(c))) return false;
    return true;
}

// Random 6-digit code, e.g. "042917".
std::string makeCode() {
    static std::mt19937 rng(std::random_device{}());
    std::uniform_int_distribution<int> digits(0, 999999);
    char out[8];
    std::snprintf(out, sizeof(out), "%06d", digits(rng));
    return out;
}

// Email box, "Send code" button, then a code box + "Verify" once a code is out.
// 'id' keeps two copies of these fields on one page apart. Returns true when the
// address currently in 'email' has been verified (editing it afterwards un-verifies it).
bool emailVerifyFields(const char* id, char* email, size_t emailSize, EmailCheck& check, Notifier& notifier) {
    ImGui::PushID(id);
    fieldLabel("Email");
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::InputTextWithHint("##email", "name@example.com", email, emailSize);
    const std::string current = email;

    if (!current.empty() && current == check.verifiedEmail) {
        badge("Email verified", GREEN);
        ImGui::PopID();
        return true;
    }

    if (ImGui::Button(check.code.empty() || check.pendingEmail != current ? "Send code" : "Resend code")) {
        if (!notifier.isConfigured()) {
            check.status = "Email isn't set up - see Email receipts below.";
        } else if (!looksLikeEmail(current)) {
            check.status = "Enter a valid email address first.";
        } else {
            check.pendingEmail = current;
            check.code         = makeCode();
            check.expires      = std::time(nullptr) + CODE_LIFETIME_SECONDS;
            check.attemptsLeft = CODE_ATTEMPTS;
            check.codeInput[0] = '\0';
            check.status.clear();                      // the send result shows instead (below)
            notifier.sendAsyncTo(current, "Your RWA verification code: " + check.code,
                                 "Your verification code for the Draza token registry is:\n\n"
                                 "    " + check.code + "\n\n"
                                 "It expires in 10 minutes. If you didn't ask for this, you can ignore this email.");
        }
    }

    // The code box only appears while a code is out for the address that's in the box.
    const bool codeOut = !check.code.empty() && check.pendingEmail == current;
    if (codeOut) {
        ImGui::SameLine();
        ImGui::SetNextItemWidth(110);
        ImGui::InputTextWithHint("##code", "6-digit code", check.codeInput, sizeof(check.codeInput),
                                 ImGuiInputTextFlags_CharsDecimal);
        ImGui::SameLine();
        if (ImGui::Button("Verify")) {
            if (std::time(nullptr) > check.expires) {
                check.code.clear();
                check.status = "That code expired - send a new one.";
            } else if (check.code == check.codeInput) {
                check.verifiedEmail = current;
                check.code.clear();
                check.status.clear();
            } else if (--check.attemptsLeft <= 0) {
                check.code.clear();
                check.status = "Too many wrong codes - send a new one.";
            } else {
                check.status = "Wrong code. " + std::to_string(check.attemptsLeft) + " tries left.";
            }
            check.codeInput[0] = '\0';
        }
    }

    if (!check.status.empty())
        ImGui::TextColored(RED, "%s", check.status.c_str());
    else if (codeOut)
        ImGui::TextColored(notifier.lastSucceeded() ? GREY : RED, "%s", notifier.lastStatus().c_str());

    ImGui::PopID();
    return false;
}

// "17 Nov 2026, 14:02" in local time, for receipts.
std::string receiptTime() {
    std::time_t t = std::time(nullptr);
    char out[64];
    std::strftime(out, sizeof(out), "%d %b %Y, %H:%M", std::localtime(&t));
    return out;
}

// Emails each side of a transfer that has a verified email:
//   settled  -> sender gets a receipt, receiver gets a confirmation
//   rejected -> only the sender is told, with every check and why it failed
// Returns the IDs that were emailed, e.g. "A0001, A0002" ("" if nobody was).
std::string sendTransferReceipts(Notifier& notifier, HolderRegistry& registry, const Asset& asset,
                                 const std::string& from, const std::string& to, uint64_t amount, bool settled,
                                 const std::vector<AuditEntry>& checks, uint64_t fromBalance, uint64_t toBalance) {
    if (!notifier.enabled() || !notifier.isConfigured()) return "";

    const Holder* sender   = registry.findHolder(from);
    const Holder* receiver = registry.findHolder(to);
    const std::string senderName   = sender   ? sender->name   : from;
    const std::string receiverName = receiver ? receiver->name : to;
    const std::string tokens       = std::to_string(amount) + " " + asset.symbol + " tokens";

    std::string details = "Asset:   " + asset.name + " (" + asset.symbol + ")\n"
                          "From:    " + from + " - " + senderName + "\n"
                          "To:      " + to + " - " + receiverName + "\n"
                          "Tokens:  " + std::to_string(amount) + "\n"
                          "Value:   " + money(amount * asset.priceCents) + "\n"
                          "Time:    " + receiptTime() + "\n";
    std::string checkLines = "\nCompliance checks:\n";
    for (const AuditEntry& e : checks)
        checkLines += std::string("  ") + (entryPassed(e) ? "PASS  " : "FAIL  ") +
                      entryEvent(e) + " - " + entryReason(e) + "\n";

    std::string emailed;
    if (sender && !sender->email.empty()) {
        std::string subject, body = "Hi " + senderName + ",\n\n";
        if (settled) {
            subject = "Receipt: you sent " + tokens + " to " + to;
            body   += "Your transfer has settled. This is your receipt.\n\n" + details +
                      "Your new balance: " + std::to_string(fromBalance) + " " + asset.symbol + "\n";
        } else {
            subject = "Transfer rejected: " + tokens + " to " + to;
            body   += "Your transfer was rejected by the compliance checks. No tokens moved.\n\n" + details;
        }
        notifier.sendAsyncTo(sender->email, subject, body + checkLines);
        emailed = from;
    }
    if (settled && receiver && !receiver->email.empty() && to != from) {
        std::string subject = "Confirmation: you received " + tokens + " from " + from;
        std::string body    = "Hi " + receiverName + ",\n\n"
                              "Tokens have been transferred to you.\n\n" + details +
                              "Your new balance: " + std::to_string(toBalance) + " " + asset.symbol + "\n";
        notifier.sendAsyncTo(receiver->email, subject, body + checkLines);
        emailed += (emailed.empty() ? "" : ", ") + to;
    }
    return emailed;
}

// ---------------------------------------------------------------------------
// Wallets + whitelisting
// ---------------------------------------------------------------------------

// A contract or wallet address: "0x" followed by 40 hex characters, and not 0x000...000 (the chain's "nothing here").
bool looksLikeAddress(const std::string& s) {
    if (s.size() != 42 || s[0] != '0' || (s[1] != 'x' && s[1] != 'X')) return false;
    bool allZero = true;
    for (size_t i = 2; i < s.size(); i++) {
        if (!std::isxdigit(static_cast<unsigned char>(s[i]))) return false;
        if (s[i] != '0') allZero = false;
    }
    return !allZero;
}

// The ID of another holder already using this wallet, or "" if it's free.
// Letter case doesn't matter in addresses: 0xAB... and 0xab... are the same wallet.
std::string walletOwner(const HolderRegistry& registry, const std::string& wallet, const std::string& exceptId = "") {
    auto lower = [](std::string s) {
        for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return s;
    };
    const std::string wanted = lower(wallet);
    for (const auto& entry : registry.getHolders())
        if (entry.first != exceptId && !entry.second.wallet.empty() && lower(entry.second.wallet) == wanted)
            return entry.first;
    return "";
}

// "0x4cA44A0B2098d65f6fd1B959E53FFd61bB5ac328" -> "0x4cA4...c328", for narrow table columns.
std::string shortAddress(const std::string& s) {
    return s.size() > 12 ? s.substr(0, 6) + "..." + s.substr(s.size() - 4) : s;
}

// Checks a wallet typed into a form. Returns "" if it's fine (or empty = no wallet), else the problem.
std::string checkWallet(const HolderRegistry& registry, const std::string& wallet, const std::string& exceptId = "") {
    if (wallet.empty()) return "";
    if (!looksLikeAddress(wallet)) return "The wallet must be 0x followed by 40 hex characters.";
    std::string owner = walletOwner(registry, wallet, exceptId);
    if (!owner.empty()) return "That wallet already belongs to " + owner + ".";
    return "";
}

// After a holder gets a wallet: if on-chain is switched on, queue their whitelisting on every
// asset token. Returns a note for the status message ("" if there's nothing to say).
std::string whitelistHolder(OnChainBridge& bridge, const HolderRegistry& registry, const AssetBook& assets,
                            const std::set<std::string>& allowed, const std::string& holderId) {
    const Holder* h = registry.findHolder(holderId);
    if (!h || h->wallet.empty() || !bridge.enabled() || !bridge.isConfigured()) return "";
    if (!approvedForChain(*h, allowed)) return " - not whitelisted on-chain (needs KYC and a permitted country)";
    std::vector<WhitelistJob> jobs = buildWhitelistJobs(registry, assets.assets(), allowed, holderId);
    if (jobs.empty()) return "";
    bridge.whitelistAsync(jobs);
    return " - whitelisting on " + std::to_string(jobs.size()) + " token(s) in the background (see On-Chain page)";
}

// After an asset gets a token: if on-chain is switched on, queue whitelisting every approved
// holder with a wallet on it. Returns a note for the status message ("" if nothing was queued).
std::string whitelistAssetHolders(OnChainBridge& bridge, const HolderRegistry& registry, const AssetBook& assets,
                                  const std::set<std::string>& allowed, const std::string& assetId) {
    if (!bridge.enabled() || !bridge.isConfigured()) return "";
    std::vector<WhitelistJob> jobs = buildWhitelistJobs(registry, assets.assets(), allowed, "", assetId);
    if (jobs.empty()) return "";
    bridge.whitelistAsync(jobs);
    return " Whitelisting " + std::to_string(jobs.size()) + " holder(s) on it in the background.";
}

// ---------------------------------------------------------------------------
// Asset form checks
// ---------------------------------------------------------------------------

// A token symbol: 2 to 10 capital letters or digits, e.g. "MAPLE", "GOLD1".
bool validSymbol(const std::string& s) {
    if (s.size() < 2 || s.size() > 10) return false;
    for (char c : s)
        if (!std::isupper(static_cast<unsigned char>(c)) && !std::isdigit(static_cast<unsigned char>(c))) return false;
    return true;
}

// Checks a new asset before anything is created. Returns "" if it's fine, else the problem.
std::string checkNewAsset(const Asset& a, const AssetBook& assets) {
    for (const Asset& existing : assets.assets())
        if (existing.symbol == a.symbol || existing.id == a.id) return a.symbol + " is already used.";
    if (a.name.empty())             return "Enter a name.";
    if (!validSymbol(a.symbol))     return "The symbol must be 2-10 capital letters or digits.";
    if (a.maxSupply == 0)           return "Total tokens must be more than 0.";
    if (a.priceCents == 0)          return "The price must be at least $0.01.";
    if (!a.contractAddress.empty() && !looksLikeAddress(a.contractAddress))
                                    return "The contract must be 0x followed by 40 hex characters (not all zeros).";
    return "";
}

// Saves the asset (database first), then adds it to the app. Sets 'status' either way.
bool addNewAsset(const Asset& a, AssetBook& assets, Database& db, std::string& status) {
    if (!db.saveAsset(a)) {
        status = "Could not save " + a.symbol + " to the database - not added.";
        if (!a.contractAddress.empty())   // the token exists on-chain: don't lose its address
            status += " Its token is " + a.contractAddress + " - add the asset again with this contract.";
        return false;
    }
    if (!assets.add(a)) { status = "Could not add " + a.symbol + "."; return false; }
    status = "Added " + a.symbol + (a.contractAddress.empty() ? "" : " with token " + a.contractAddress) +
             ". It's now the active asset.";
    return true;
}

} // namespace

// ===========================================================================
// THEME + FONTS
// ===========================================================================

void applyTheme() {
    ImGuiStyle& s = ImGui::GetStyle();
    ImGui::StyleColorsDark(&s);   // start from dark, then override everything visible

    // Shape: rounded, roomy, no harsh borders.
    s.WindowRounding    = 0;
    s.ChildRounding     = 14;
    s.FrameRounding     = 8;
    s.PopupRounding     = 10;
    s.GrabRounding      = 8;
    s.ScrollbarRounding = 8;
    s.WindowBorderSize  = 0;
    s.ChildBorderSize   = 1;
    s.PopupBorderSize   = 1;
    s.FrameBorderSize   = 0;
    s.WindowPadding     = ImVec2(16, 16);
    s.FramePadding      = ImVec2(12, 8);
    s.ItemSpacing       = ImVec2(12, 10);
    s.ItemInnerSpacing  = ImVec2(8, 6);
    s.CellPadding       = ImVec2(10, 8);
    s.ScrollbarSize     = 12;
    s.SeparatorTextBorderSize = 1;

    ImVec4* c = s.Colors;
    c[ImGuiCol_Text]                 = TEXT;
    c[ImGuiCol_TextDisabled]         = GREY;
    c[ImGuiCol_WindowBg]             = BG;
    c[ImGuiCol_ChildBg]              = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_PopupBg]              = SURFACE;
    c[ImGuiCol_Border]               = BORDER;
    c[ImGuiCol_BorderShadow]         = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_FrameBg]              = INPUT;
    c[ImGuiCol_FrameBgHovered]       = ImVec4(0.110f, 0.157f, 0.365f, 1.0f);
    c[ImGuiCol_FrameBgActive]        = ImVec4(0.133f, 0.188f, 0.427f, 1.0f);
    c[ImGuiCol_TitleBg]              = SURFACE;
    c[ImGuiCol_TitleBgActive]        = SURFACE;
    c[ImGuiCol_TitleBgCollapsed]     = SURFACE;
    c[ImGuiCol_MenuBarBg]            = SURFACE;
    c[ImGuiCol_ScrollbarBg]          = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_ScrollbarGrab]        = BORDER;
    c[ImGuiCol_ScrollbarGrabHovered] = ACCENT_PRESSED;
    c[ImGuiCol_ScrollbarGrabActive]  = ACCENT;
    c[ImGuiCol_CheckMark]            = ACCENT;
    c[ImGuiCol_SliderGrab]           = ACCENT;
    c[ImGuiCol_SliderGrabActive]     = ACCENT_HOVER;
    c[ImGuiCol_Button]               = ACCENT;
    c[ImGuiCol_ButtonHovered]        = ACCENT_HOVER;
    c[ImGuiCol_ButtonActive]         = ACCENT_PRESSED;
    c[ImGuiCol_Header]               = withAlpha(ACCENT, 0.35f);   // selected row in dropdowns
    c[ImGuiCol_HeaderHovered]        = withAlpha(ACCENT, 0.50f);
    c[ImGuiCol_HeaderActive]         = withAlpha(ACCENT, 0.65f);
    c[ImGuiCol_Separator]            = BORDER;
    c[ImGuiCol_SeparatorHovered]     = ACCENT;
    c[ImGuiCol_SeparatorActive]      = ACCENT_HOVER;
    c[ImGuiCol_ResizeGrip]           = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_PlotHistogram]        = ACCENT;                     // progress bars
    c[ImGuiCol_PlotHistogramHovered] = ACCENT_HOVER;
    c[ImGuiCol_TableHeaderBg]        = INPUT;
    c[ImGuiCol_TableBorderStrong]    = BORDER;
    c[ImGuiCol_TableBorderLight]     = withAlpha(BORDER, 0.7f);
    c[ImGuiCol_TableRowBg]           = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_TableRowBgAlt]        = ImVec4(1, 1, 1, 0.025f);
    c[ImGuiCol_TextSelectedBg]       = withAlpha(ACCENT, 0.45f);
    c[ImGuiCol_ModalWindowDimBg]     = withAlpha(SURFACE, 0.7f);
}

void loadFonts() {
    // Avenir Next ships with macOS. Face 7 = Regular, face 2 = Demi Bold.
    // If the file is missing, ImGui's built-in font is used instead.
    const char* path = "/System/Library/Fonts/Avenir Next.ttc";
    FILE* f = std::fopen(path, "rb");
    if (!f) return;
    std::fclose(f);

    ImGuiIO& io = ImGui::GetIO();
    ImFontConfig cfg;
    cfg.FontNo    = 7;
    g_fontRegular = io.Fonts->AddFontFromFileTTF(path, 16.0f, &cfg);   // first font added = default
    cfg.FontNo    = 2;
    g_fontBold    = io.Fonts->AddFontFromFileTTF(path, 16.0f, &cfg);
}

// ===========================================================================
// NAV BAR + PAGE HEADER
// ===========================================================================

void drawNavBar(int& page, const AssetBook& assets, int& activeAsset) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float  w = ImGui::GetContentRegionAvail().x;
    const float  h = 68;

    // Bar background + a thin border line along the bottom.
    dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), col(SURFACE));
    dl->AddRectFilled(ImVec2(p.x, p.y + h - 1), ImVec2(p.x + w, p.y + h), col(BORDER));

    // Logo: accent tile with the "D" monogram.
    const float  tile = 34;
    const ImVec2 lp(p.x + 32, p.y + (h - tile) * 0.5f);
    dl->AddRectFilled(lp, ImVec2(lp.x + tile, lp.y + tile), col(ACCENT), 9);
    ImGui::PushFont(g_fontBold, 20.0f);
    const ImVec2 ds = ImGui::CalcTextSize("D");
    dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(),
                ImVec2(lp.x + (tile - ds.x) * 0.5f, lp.y + (tile - ds.y) * 0.5f), col(WHITE), "D");

    // Wordmark.
    dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(), ImVec2(lp.x + tile + 12, p.y + 14), col(WHITE), "Draza");
    ImGui::PopFont();
    ImGui::PushFont(g_fontBold, 11.0f);
    dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(), ImVec2(lp.x + tile + 12, p.y + 38), col(GREY), "RWA COMPLIANCE");
    ImGui::PopFont();

    // Links.
    float x = p.x + 250;
    ImGui::PushFont(g_fontBold, 15.0f);
    for (int i = 0; i < PAGE_COUNT; i++) {
        const ImVec2 ts  = ImGui::CalcTextSize(PAGE_NAMES[i]);
        const float  pad = 16, bw = ts.x + pad * 2;

        ImGui::SetCursorScreenPos(ImVec2(x, p.y));
        ImGui::PushID(i);
        if (ImGui::InvisibleButton("nav", ImVec2(bw, h - 2))) page = i;
        ImGui::PopID();
        const bool hovered = ImGui::IsItemHovered();
        const bool active  = (page == i);

        if (hovered && !active)
            dl->AddRectFilled(ImVec2(x + 2, p.y + 16), ImVec2(x + bw - 2, p.y + h - 16), col(ImVec4(1, 1, 1, 0.05f)), 8);
        dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(), ImVec2(x + pad, p.y + (h - ts.y) * 0.5f),
                    col(active || hovered ? WHITE : GREY), PAGE_NAMES[i]);
        if (active)
            dl->AddRectFilled(ImVec2(x + pad, p.y + h - 6), ImVec2(x + bw - pad, p.y + h - 2), col(ACCENT), 2);
        x += bw + 4;
    }
    ImGui::PopFont();

    // Right side: which asset every page is working on. Switching keeps each asset's balances.
    const auto& list = assets.assets();
    if (!list.empty()) {
        if (activeAsset < 0 || activeAsset >= static_cast<int>(list.size())) activeAsset = 0;
        const float comboW = 260;
        ImGui::SetCursorScreenPos(ImVec2(p.x + w - 32 - comboW, p.y + (h - ImGui::GetFrameHeight()) * 0.5f));
        ImGui::SetNextItemWidth(comboW);
        const Asset& current = list[activeAsset];
        std::string preview = current.symbol + "  -  " + current.name;
        if (ImGui::BeginCombo("##active_asset", preview.c_str())) {
            for (int i = 0; i < static_cast<int>(list.size()); i++) {
                std::string label = list[i].symbol + "  -  " + list[i].name +
                                    "  (" + displayName(list[i].type) + ")";
                if (ImGui::Selectable(label.c_str(), i == activeAsset)) activeAsset = i;
                if (i == activeAsset) ImGui::SetItemDefaultFocus();
            }
            ImGui::EndCombo();
        }
    }

    // Reserve the bar's space so the page content starts below it.
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(w, h));
}

void drawPageHeader(int page, const Asset& asset) {
    static const char* const titles[PAGE_COUNT] = {
        "Investor registry", "Token issuance", "Transfers", "Audit trail", "Reports", "On-Chain", "Assets"};
    if (page < 0 || page >= PAGE_COUNT) page = 0;

    const std::string subtitles[PAGE_COUNT] = {
        "Onboard investors and track who owns " + asset.name + ".",
        "Turn investment dollars into " + asset.symbol + " tokens at " + money(asset.priceCents) + " each.",
        "Every transfer runs KYC, jurisdiction, lock-up and ownership-cap checks.",
        "Append-only record of every compliance decision.",
        "Cap table, supply and compliance outcomes for " + asset.symbol + ".",
        "Settle " + asset.symbol + " transfers on the Sepolia test network.",
        "Add assets to tokenize and choose which one you're working on."};

    // Eyebrow, e.g. "TOKENIZED REAL ESTATE  /  MAPLE".
    std::string eyebrow = "TOKENIZED " + displayName(asset.type) + "  /  " + asset.symbol;
    for (char& c : eyebrow) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));

    boldText(eyebrow.c_str(), 12.0f, ACCENT);
    boldText(titles[page], 32.0f, WHITE);
    ImGui::TextColored(GREY, "%s", subtitles[page].c_str());
    ImGui::Dummy(ImVec2(0, 10));
}

// ===========================================================================
// STATUS STRIP — row of key-number cards on every page (for the active asset)
// ===========================================================================

void drawStatusStrip(HolderRegistry& registry, Ledger& book, const Asset& asset, Audit& audit) {
    const uint64_t minted = sumOfBalances(registry, book);
    const float gap   = 16;
    const float width = (ImGui::GetContentRegionAvail().x - gap * 5) / 6;

    kpiCard("kpi_asset", "Asset value", money(asset.valuationCents()), asset.name, width);
    ImGui::SameLine(0, gap);
    kpiCard("kpi_price", "Token price", money(asset.priceCents), "per " + asset.symbol + " token", width);
    ImGui::SameLine(0, gap);
    kpiCard("kpi_minted", "Minted",
            std::to_string(minted) + " / " + std::to_string(asset.maxSupply), "",
            width, static_cast<float>(minted) / static_cast<float>(asset.maxSupply));
    ImGui::SameLine(0, gap);
    kpiCard("kpi_holders", "Holders", std::to_string(registry.getHolders().size()), "registered investors", width);
    ImGui::SameLine(0, gap);
    kpiCard("kpi_transfers", "Transfers settled", std::to_string(g_settled),
            std::to_string(g_rejected) + " rejected", width);
    ImGui::SameLine(0, gap);
    kpiCard("kpi_audit", "Audit entries", std::to_string(audit.getEntries().size()), "append-only", width);

    ImGui::Dummy(ImVec2(0, 8));
}

// ===========================================================================
// TAB 1 — HOLDERS
// ===========================================================================

void drawHoldersTab(HolderRegistry& registry, AssetBook& assets, Ledger& book, const Asset& asset, Database& db,
                    const std::vector<JurisdictionInfo>& countries, Notifier& notifier,
                    OnChainBridge& bridge, const std::set<std::string>& allowed) {
    // ---- form values (static = kept between frames) ----
    static char name[64]     = "";
    static char email[128]   = "";
    static EmailCheck emailCheck;
    static char wallet[64]   = "";
    static int  countryIndex = 0;
    static bool kyc          = true;
    static int  lockDays     = 0;
    static std::string status;

    // ---- "update an existing holder" values ----
    static int  existingIndex = 0;
    static char existingEmail[128] = "";
    static EmailCheck existingCheck;
    static char existingWallet[64] = "";
    static std::string existingStatus;

    const float height = fillHeight();

    // Left card: the form.
    beginCard("holders_form", ImVec2(400, height));
    heading("Register a holder");
    fieldLabel("Full name");
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::InputTextWithHint("##name", "e.g. Jane Smith", name, sizeof(name));
    const bool emailVerified = emailVerifyFields("new_holder", email, sizeof(email), emailCheck, notifier);
    fieldLabel("Wallet address (optional, needed for on-chain)");
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::InputTextWithHint("##wallet", "0x...", wallet, sizeof(wallet), ImGuiInputTextFlags_CharsNoBlank);
    drawCountryPicker(countries, countryIndex);
    fieldLabel("Lock-up days");
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::InputInt("##lockdays", &lockDays);
    if (lockDays < 0) lockDays = 0;
    ImGui::Checkbox("KYC verified", &kyc);
    ImGui::Dummy(ImVec2(0, 4));

    if (primaryButton("Register holder")) {
        const std::string walletProblem = checkWallet(registry, wallet);
        if (name[0] == '\0') {
            status = "Enter a name first.";
        } else if (!emailVerified) {
            status = "Verify the holder's email first (Send code, then Verify).";
        } else if (!walletProblem.empty()) {
            status = walletProblem;
        } else if (countries.empty()) {
            status = "No countries loaded - cannot register.";
        } else {
            Holder h;                                  // id left empty -> the registry makes one
            h.name             = name;
            h.KYCVerified      = kyc;
            h.jurisdictionCode = countries[countryIndex].code;
            h.lockupEndDate    = lockDays > 0 ? std::time(nullptr) + lockDays * SECONDS_PER_DAY : 0;
            h.email            = email;                // already verified above
            h.wallet           = wallet;               // "" = no wallet (off-chain only)

            std::string id = registry.addHolder(h);   // ENGINE: create the holder
            if (id.empty()) {
                status = "Registration failed.";
            } else {
                assets.openAccountEverywhere(id);      // ENGINE: a 0-token account in every asset
                h.id = id;                             // the registry picked the ID; save it with that ID
                status = "Registered " + id + " (" + std::string(name) + ")";
                if (!db.saveHolderToDb(h)) status += " - NOT saved to database";   // DATABASE
                else status += whitelistHolder(bridge, registry, assets, allowed, id);   // CHAIN (background)
                name[0]   = '\0';                      // clear the form for the next person
                email[0]  = '\0';
                wallet[0] = '\0';
                emailCheck = EmailCheck();
            }
        }
    }
    if (!status.empty()) ImGui::TextColored(ACCENT, "%s", status.c_str());

    // ---- Existing holders (e.g. registered before) can add a verified email or a wallet ----
    ImGui::Dummy(ImVec2(0, 8));
    heading("Update a holder");
    std::vector<std::string> ids, labels;
    holderLists(registry, book, ids, labels);
    holderCombo("Holder", labels, existingIndex);
    if (!ids.empty()) {
        const Holder* picked = registry.findHolder(ids[existingIndex]);
        if (picked && !picked->email.empty())
            ImGui::TextColored(GREY, "Current email: %s", picked->email.c_str());

        const bool verified = emailVerifyFields("existing_holder", existingEmail, sizeof(existingEmail),
                                                existingCheck, notifier);
        ImGui::BeginDisabled(!verified);
        if (ImGui::Button("Save email", ImVec2(-FLT_MIN, 0)) && picked) {
            Holder updated = *picked;
            updated.email  = existingEmail;
            registry.updateHolder(updated);                                  // ENGINE
            existingStatus = "Saved email for " + updated.id;
            if (!db.updateHolderEmail(updated.id, updated.email))             // DATABASE
                existingStatus += " - NOT saved to database";
            existingEmail[0] = '\0';
            existingCheck = EmailCheck();
        }
        ImGui::EndDisabled();

        // Wallet: database first, so the app never shows a wallet the database refused.
        ImGui::Dummy(ImVec2(0, 4));
        if (picked && !picked->wallet.empty())
            ImGui::TextColored(GREY, "Current wallet: %s", picked->wallet.c_str());
        fieldLabel("Wallet address");
        ImGui::SetNextItemWidth(-FLT_MIN);
        ImGui::InputTextWithHint("##existing_wallet", "0x...", existingWallet, sizeof(existingWallet),
                                 ImGuiInputTextFlags_CharsNoBlank);
        if (ImGui::Button("Save wallet", ImVec2(-FLT_MIN, 0)) && picked) {
            const std::string problem = checkWallet(registry, existingWallet, picked->id);
            if (existingWallet[0] == '\0') {
                existingStatus = "Enter a wallet address first.";
            } else if (!problem.empty()) {
                existingStatus = problem;
            } else if (!db.updateHolderWallet(picked->id, existingWallet)) {   // DATABASE
                existingStatus = "Could not save the wallet to the database - not changed.";
            } else {
                Holder updated = *picked;
                updated.wallet = existingWallet;
                registry.updateHolder(updated);                               // ENGINE
                existingStatus = "Saved wallet for " + updated.id +
                                 whitelistHolder(bridge, registry, assets, allowed, updated.id);   // CHAIN
                existingWallet[0] = '\0';
            }
        }
    }
    if (!existingStatus.empty()) ImGui::TextColored(ACCENT, "%s", existingStatus.c_str());

    // ---- Sender account + receipts switch ----
    ImGui::Dummy(ImVec2(0, 8));
    heading("Email receipts");
    if (!notifier.isConfigured()) {
        ImGui::TextColored(RED, "Not set up.");
        ImGui::TextWrapped("In Xcode: Product > Scheme > Edit Scheme > Run > Arguments > Environment Variables. "
                           "Add RWA_GMAIL_USER (your Gmail address) and RWA_GMAIL_APP_PASSWORD "
                           "(the 16-character app password, no spaces). Then run the app again.");
    } else {
        ImGui::TextColored(GREY, "Sending from: %s", notifier.sender().c_str());
        bool on = notifier.enabled();
        if (ImGui::Checkbox("Email transfer receipts", &on)) notifier.setEnabled(on);
        ImGui::TextWrapped("Settled: sender gets a receipt, receiver a confirmation. "
                           "Rejected: sender gets the reasons.");
        ImGui::TextColored(notifier.lastSucceeded() ? GREEN : GREY, "%s", notifier.lastStatus().c_str());
    }
    endCard();

    // Right card: the table.
    ImGui::SameLine(0, 20);
    beginCard("holders_table", ImVec2(0, height));
    heading(("Holders (" + std::to_string(registry.getHolders().size()) + ")").c_str());

    if (ImGui::BeginTable("holders", 9, TABLE_FLAGS | ImGuiTableFlags_ScrollY)) {
        ImGui::TableSetupScrollFreeze(0, 1);           // header stays visible while scrolling
        ImGui::TableSetupColumn("ID");
        ImGui::TableSetupColumn("Name");
        ImGui::TableSetupColumn("Email");
        ImGui::TableSetupColumn("Wallet");
        ImGui::TableSetupColumn("Country");
        ImGui::TableSetupColumn("KYC");
        ImGui::TableSetupColumn("Lock-up");
        ImGui::TableSetupColumn(asset.symbol.c_str());     // balance of the active asset
        ImGui::TableSetupColumn("Ownership");
        tableHeaders();

        const std::time_t now = std::time(nullptr);
        for (const auto& entry : registry.getHolders()) {   // entry.first = ID, entry.second = Holder
            const std::string& id = entry.first;
            const Holder& h       = entry.second;
            uint64_t balance      = book.getBalance(id);

            ImGui::TableNextRow();
            ImGui::TableNextColumn(); ImGui::TextColored(ACCENT, "%s", id.c_str());
            ImGui::TableNextColumn(); ImGui::TextUnformatted(h.name.c_str());
            ImGui::TableNextColumn();
            if (h.email.empty()) ImGui::TextColored(GREY, "-");
            else                 ImGui::TextUnformatted(h.email.c_str());
            ImGui::TableNextColumn();
            if (h.wallet.empty()) ImGui::TextColored(GREY, "-");
            else {
                ImGui::TextUnformatted(shortAddress(h.wallet).c_str());
                ImGui::SetItemTooltip("%s", h.wallet.c_str());   // hover to see the full address
            }
            ImGui::TableNextColumn(); ImGui::TextUnformatted(h.jurisdictionCode.c_str());
            ImGui::TableNextColumn(); badge(h.KYCVerified ? "Verified" : "Pending", h.KYCVerified ? GREEN : RED);
            ImGui::TableNextColumn();
            if (h.lockupEndDate > now) ImGui::Text("%ld days", static_cast<long>((h.lockupEndDate - now) / SECONDS_PER_DAY) + 1);
            else                       ImGui::TextColored(GREY, "-");
            ImGui::TableNextColumn(); ImGui::Text("%llu", static_cast<unsigned long long>(balance));
            ImGui::TableNextColumn(); ImGui::TextUnformatted(ownershipPercent(balance, asset.maxSupply).c_str());
        }
        ImGui::EndTable();
    }
    endCard();
}

// ===========================================================================
// TAB 2 — MINT
// ===========================================================================

void drawMintTab(HolderRegistry& registry, Ledger& book, const Asset& asset, Database& db,
                 OnChainBridge& bridge, const std::set<std::string>& allowed) {
    static int selected = 0;
    static int dollars  = 0;
    static std::string status;
    struct Issuance { std::string id; std::string symbol; uint64_t cents; uint64_t tokens; uint64_t refund; bool ok; };
    static std::vector<Issuance> issued;               // GUI's own list (the ledger's history is private)

    // An on-chain mint waiting for its block. It runs on another thread so the window keeps drawing.
    static std::future<ChainResult> mintJob;
    static bool     minting = false;
    static Issuance pendingMint;                       // what's being minted, to finish it afterwards
    static std::string pendingAssetId;                 // the asset it started in (the user may switch)
    static Ledger*  pendingBook = nullptr;             // that asset's ledger (never moves: see AssetBook)

    std::vector<std::string> ids, labels;
    holderLists(registry, book, ids, labels);

    uint64_t minted    = sumOfBalances(registry, book);
    uint64_t remaining = asset.maxSupply - minted;
    const float height = fillHeight();

    beginCard("mint_form", ImVec2(400, height));
    heading(("Issue " + asset.symbol + " tokens").c_str());
    holderCombo("Holder", labels, selected);
    fieldLabel("Investment ($)");
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::InputInt("##dollars", &dollars, 50, 1000);
    if (dollars < 0) dollars = 0;

    // Live preview: recalculated every frame as the user types.
    uint64_t cents  = static_cast<uint64_t>(dollars) * 100;
    uint64_t tokens = asset.priceCents ? cents / asset.priceCents : 0;   // whole tokens
    uint64_t refund = cents - tokens * asset.priceCents;                 // leftover cents
    ImGui::Dummy(ImVec2(0, 2));
    keyValue("Tokens", std::to_string(tokens) + " " + asset.symbol, WHITE);
    keyValue("Refund", money(refund));
    keyValue("Supply after", std::to_string(minted + tokens) + " / " + std::to_string(asset.maxSupply));
    ImGui::Dummy(ImVec2(0, 4));

    // With on-chain on, tokens are minted on Sepolia FIRST, then saved, then shown in the app.
    const bool onChain = bridge.enabled() && bridge.isConfigured();
    if (onChain) ImGui::TextColored(GREEN, "On-chain is ON: tokens are also minted on Sepolia (about 15 s).");
    else         ImGui::TextColored(GREY, "On-chain is OFF: this mint is recorded in the app only.");

    ImGui::BeginDisabled(minting);                     // one mint at a time
    bool clicked = primaryButton(onChain ? "Mint tokens on-chain" : "Mint tokens");
    ImGui::EndDisabled();

    if (clicked && !ids.empty()) {
        const std::string& id = ids[selected];
        const Holder* holder  = registry.findHolder(id);
        bool allowedToMint = book.canMint(id, tokens);  // ENGINE: refuses 0 or past the supply cap

        if (!allowedToMint) {
            issued.push_back({id, asset.symbol, cents, tokens, refund, false});
            status = tokens == 0 ? "Enter at least " + money(asset.priceCents) + " (one token)."
                                 : "Refused: only " + std::to_string(remaining) + " tokens left.";
        } else if (!onChain) {
            // DATABASE first, so memory never shows tokens the database doesn't have.
            bool ok = db.recordMintToDb(asset.id, id, tokens) && book.mint(id, tokens);
            issued.push_back({id, asset.symbol, cents, tokens, refund, ok});
            status = ok ? "Minted " + std::to_string(tokens) + " " + asset.symbol + " to " + id
                        : "Refused: could not save to the database - nothing minted.";
        } else if (asset.contractAddress.empty()) {
            status = asset.symbol + " has no token contract - switch on-chain off to mint off-chain.";
        } else if (!holder || holder->wallet.empty()) {
            status = id + " has no wallet - add one on the Holders page first.";
        } else if (!approvedForChain(*holder, allowed)) {
            status = id + " can't hold tokens on-chain (needs KYC and a permitted country).";
        } else {
            // CHAIN first, in the background. Nothing is saved until it's in a block.
            pendingMint    = {id, asset.symbol, cents, tokens, refund, false};
            pendingAssetId = asset.id;
            pendingBook    = &book;
            minting        = true;
            status         = "Minting " + std::to_string(tokens) + " " + asset.symbol + " to " + id + " on Sepolia...";
            // Copies go into the thread; the bridge lives in main() until the app quits.
            mintJob = std::async(std::launch::async, [&bridge, token = asset.contractAddress,
                                                      wallet = holder->wallet, tokens]() {
                return bridge.mintOnChain(token, wallet, tokens);
            });
        }
    }

    // Checked once per frame: has the on-chain mint finished?
    if (minting && mintJob.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        ChainResult chain = mintJob.get();
        minting = false;
        Issuance done = pendingMint;
        const std::string what = std::to_string(done.tokens) + " " + done.symbol + " to " + done.id;
        if (!chain.ok) {
            status = "Not minted: " + chain.error + " - nothing was recorded.";
        } else if (!db.recordMintToDb(pendingAssetId, done.id, done.tokens)) {          // DATABASE
            // The tokens exist on-chain but not in the app. Say so plainly, with the transaction.
            status = "RECONCILE: minted " + what + " on-chain (tx " + chain.txHash +
                     ") but the database save failed. Fix the database, then restart.";
        } else if (!pendingBook->mint(done.id, done.tokens)) {                            // ENGINE
            status = "RECONCILE: minted and saved " + what + ", but the app refused it - restart to reload.";
        } else {
            done.ok = true;
            status = "Minted " + what + " on-chain (tx " + shortAddress(chain.txHash) + ").";
        }
        issued.push_back(done);
    }
    if (minting) ImGui::TextColored(GREY, "Waiting for the mint to be confirmed...");
    if (!status.empty()) ImGui::TextColored(ACCENT, "%s", status.c_str());

    ImGui::Dummy(ImVec2(0, 8));
    heading("Supply");
    float fraction = static_cast<float>(minted) / static_cast<float>(asset.maxSupply);
    std::string overlay = std::to_string(minted) + " / " + std::to_string(asset.maxSupply);
    ImGui::ProgressBar(fraction, ImVec2(-FLT_MIN, 0), overlay.c_str());   // -FLT_MIN = full width
    ImGui::TextColored(GREY, "%llu tokens left | %s", static_cast<unsigned long long>(remaining),
                       money(remaining * asset.priceCents).c_str());
    endCard();

    ImGui::SameLine(0, 20);
    beginCard("mint_table", ImVec2(0, height));
    heading("Recent issuances (this session)");
    if (ImGui::BeginTable("issued", 6, TABLE_FLAGS | ImGuiTableFlags_ScrollY)) {
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn("Holder");
        ImGui::TableSetupColumn("Asset");
        ImGui::TableSetupColumn("Paid");
        ImGui::TableSetupColumn("Tokens");
        ImGui::TableSetupColumn("Refund");
        ImGui::TableSetupColumn("Result");
        tableHeaders();
        for (int i = static_cast<int>(issued.size()) - 1; i >= 0; i--) {   // newest first
            const Issuance& r = issued[i];
            ImGui::TableNextRow();
            ImGui::TableNextColumn(); ImGui::TextColored(ACCENT, "%s", r.id.c_str());
            ImGui::TableNextColumn(); ImGui::TextUnformatted(r.symbol.c_str());
            ImGui::TableNextColumn(); ImGui::TextUnformatted(money(r.cents).c_str());
            ImGui::TableNextColumn(); ImGui::Text("%llu", static_cast<unsigned long long>(r.tokens));
            ImGui::TableNextColumn(); ImGui::TextUnformatted(money(r.refund).c_str());
            ImGui::TableNextColumn(); badge(r.ok ? "MINTED" : "REFUSED", r.ok ? GREEN : RED);
        }
        ImGui::EndTable();
    }
    if (issued.empty()) ImGui::TextColored(GREY, "Nothing minted yet this session.");
    endCard();
}

// ===========================================================================
// TAB 3 — TRANSFER
// ===========================================================================

void drawTransferTab(HolderRegistry& registry, Ledger& book, const Asset& asset, TransferCoordinator& coord,
                     Audit& audit, Notifier& notifier) {
    // A transfer waiting for the blockchain. The chain call runs on another thread so the window keeps drawing.
    static std::future<ChainResult> chainJob;
    static PendingTransfer pending;
    static Asset pendingAsset;                         // the asset the transfer started in (the user may switch)
    static size_t auditStart = 0;
    static bool waiting = false;
    static bool justFinished = false;

    static int fromIndex = 0;
    static int toIndex   = 1;
    static int amount    = 0;
    static std::string message;

    // Result of the last submit, kept so it stays on screen.
    static bool hasResult = false;
    static bool lastOk    = false;
    static std::string lastSummary;
    static std::vector<AuditEntry> lastChecks;
    static uint64_t fromBefore = 0, toBefore = 0, fromAfter = 0, toAfter = 0;
    static std::string lastFrom, lastTo;

    std::vector<std::string> ids, labels;
    holderLists(registry, book, ids, labels);
    const float height = fillHeight();

    beginCard("transfer_form", ImVec2(420, height));
    heading(("New " + asset.symbol + " transfer").c_str());
    holderCombo("From", labels, fromIndex);
    holderCombo("To", labels, toIndex);
    fieldLabel("Tokens");
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::InputInt("##tokens", &amount);
    if (amount < 0) amount = 0;
    ImGui::Dummy(ImVec2(0, 4));

    if (coord.needsChain()) ImGui::TextColored(GREEN, "On-chain is ON: approved transfers also settle on Sepolia.");
    else                    ImGui::TextColored(GREY, "On-chain is OFF: this transfer settles in the app only.");

    ImGui::BeginDisabled(waiting);                    // one transfer at a time
    bool clicked = primaryButton("Submit transfer");
    ImGui::EndDisabled();

    if (clicked && !ids.empty()) {
        lastFrom   = ids[fromIndex];
        lastTo     = ids[toIndex];
        fromBefore = book.getBalance(lastFrom);
        toBefore   = book.getBalance(lastTo);
        auditStart = audit.getEntries().size();       // where this transfer's audit lines start
        pendingAsset = asset;

        pending = coord.begin(lastFrom, lastTo, static_cast<uint64_t>(amount));   // checks + hold (fast)
        if (pending.ok && coord.needsChain()) {
            // p = pending copies it into the thread, so the thread never reads the static.
            chainJob = std::async(std::launch::async, [&coord, p = pending]() { return coord.settleOnChain(p); });
            waiting = true;
        } else {
            lastOk = coord.finish(pending, nullptr);  // returns false right away if begin() rejected it
            justFinished = true;
        }
    }

    if (waiting) {
        ImGui::TextColored(GREY, "Waiting for the transaction to be mined...");
        if (chainJob.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {   // checked once per frame
            ChainResult chain = chainJob.get();
            lastOk = coord.finish(pending, &chain);   // DATABASE + ledger happen in here
            waiting = false;
            justFinished = true;
        }
    }

    if (justFinished) {
        justFinished = false;
        lastOk ? g_settled++ : g_rejected++;
        lastChecks.clear();                                                // copy just this transfer's lines
        const auto& entries = audit.getEntries();
        for (size_t i = auditStart; i < entries.size(); i++) lastChecks.push_back(entries[i]);

        // pending.*, not the form or the active asset: both can change while the chain call runs.
        fromAfter   = pending.ledger->getBalance(lastFrom);
        toAfter     = pending.ledger->getBalance(lastTo);
        lastSummary = lastFrom + " -> " + lastTo + " | " + std::to_string(pending.amount) + " " + pendingAsset.symbol;
        hasResult   = true;
        message.clear();

        // EMAIL: receipt / confirmation to whichever side has a verified email.
        std::string emailed = sendTransferReceipts(notifier, registry, pendingAsset, lastFrom, lastTo,
                                                   pending.amount, lastOk, lastChecks,
                                                   fromAfter, toAfter);
        if (!emailed.empty())
            message += (message.empty() ? "" : " ") + std::string(lastOk ? "Receipts" : "Rejection notice") +
                       " emailed to " + emailed + ".";
    }

    if (!message.empty()) {
        ImGui::Dummy(ImVec2(0, 4));
        ImGui::TextColored(ACCENT, "%s", message.c_str());
    }
    endCard();

    ImGui::SameLine(0, 20);
    beginCard("transfer_result", ImVec2(0, height));
    heading("Result");
    if (!hasResult) {
        ImGui::TextColored(GREY, "Submit a transfer to see every compliance check here.");
    } else {
        statusBanner(lastOk, lastSummary);
        ImGui::Dummy(ImVec2(0, 4));

        if (ImGui::BeginTable("checks", 3, TABLE_FLAGS)) {
            ImGui::TableSetupColumn("Check", ImGuiTableColumnFlags_WidthFixed, 180);
            ImGui::TableSetupColumn("Result", ImGuiTableColumnFlags_WidthFixed, 80);
            ImGui::TableSetupColumn("Reason");
            tableHeaders();
            for (const AuditEntry& e : lastChecks) {
                ImGui::TableNextRow();
                ImGui::TableNextColumn(); ImGui::TextUnformatted(entryEvent(e).c_str());
                ImGui::TableNextColumn(); badge(entryPassed(e) ? "PASS" : "FAIL", entryPassed(e) ? GREEN : RED);
                ImGui::TableNextColumn(); ImGui::TextWrapped("%s", entryReason(e).c_str());
            }
            ImGui::EndTable();
        }

        heading("Balances");
        keyValue(lastFrom.c_str(), std::to_string(fromBefore) + "  ->  " + std::to_string(fromAfter));
        keyValue(lastTo.c_str(),   std::to_string(toBefore)   + "  ->  " + std::to_string(toAfter));
    }
    endCard();
}

// ===========================================================================
// TAB 4 — AUDIT
// ===========================================================================

void drawAuditTab(Audit& audit) {
    static char holderFilter[16] = "";
    static bool failuresOnly     = false;

    beginCard("audit_card", ImVec2(0, fillHeight()));

    // Filter row.
    ImGui::SetNextItemWidth(200);
    ImGui::InputTextWithHint("##holderfilter", "Filter by holder ID", holderFilter, sizeof(holderFilter));
    ImGui::SameLine(0, 20);
    ImGui::Checkbox("Failures only", &failuresOnly);
    ImGui::SameLine(0, 20);
    if (secondaryButton("Clear filter")) { holderFilter[0] = '\0'; failuresOnly = false; }
    ImGui::Dummy(ImVec2(0, 4));

    const auto& entries = audit.getEntries();
    int shown = 0;

    if (ImGui::BeginTable("audit", 5, TABLE_FLAGS | ImGuiTableFlags_ScrollY,
                          ImVec2(0, -ImGui::GetTextLineHeightWithSpacing() * 1.5f))) {   // leave room for the count
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn("Time",   ImGuiTableColumnFlags_WidthFixed, 90);
        ImGui::TableSetupColumn("Holder", ImGuiTableColumnFlags_WidthFixed, 80);
        ImGui::TableSetupColumn("Event",  ImGuiTableColumnFlags_WidthFixed, 190);
        ImGui::TableSetupColumn("Result", ImGuiTableColumnFlags_WidthFixed, 80);
        ImGui::TableSetupColumn("Reason");
        tableHeaders();

        for (const AuditEntry& e : entries) {
            if (failuresOnly && entryPassed(e)) continue;                              // filter 1
            if (holderFilter[0] != '\0' && entryHolder(e) != holderFilter) continue;   // filter 2
            shown++;

            std::time_t t = entryTime(e);
            std::ostringstream time;
            time << std::put_time(std::localtime(&t), "%H:%M:%S");

            ImGui::TableNextRow();
            ImGui::TableNextColumn(); ImGui::TextColored(GREY, "%s", time.str().c_str());
            ImGui::TableNextColumn(); ImGui::TextColored(ACCENT, "%s", entryHolder(e).c_str());
            ImGui::TableNextColumn(); ImGui::TextUnformatted(entryEvent(e).c_str());
            ImGui::TableNextColumn(); badge(entryPassed(e) ? "PASS" : "FAIL", entryPassed(e) ? GREEN : RED);
            ImGui::TableNextColumn(); ImGui::TextUnformatted(entryReason(e).c_str());
        }
        ImGui::EndTable();
    }
    ImGui::TextColored(GREY, "Showing %d of %zu entries | append-only", shown, entries.size());
    endCard();
}

// ===========================================================================
// TAB 5 — REPORTS   (no buttons: everything is recalculated every frame)
// ===========================================================================

void drawReportsTab(HolderRegistry& registry, Ledger& book, const Asset& asset, Audit& audit) {
    uint64_t minted = sumOfBalances(registry, book);
    const uint64_t capTokens = std::max<uint64_t>(1, asset.maxSupply * CAP_BPS / 10000);   // e.g. 400 of 1600
    const float height = fillHeight();

    beginCard("cap_table", ImVec2(ImGui::GetContentRegionAvail().x * 0.6f, height));
    heading((asset.symbol + " cap table").c_str());
    if (ImGui::BeginTable("cap", 5, TABLE_FLAGS | ImGuiTableFlags_ScrollY)) {
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn("Holder");
        ImGui::TableSetupColumn("Tokens");
        ImGui::TableSetupColumn("Ownership");
        ImGui::TableSetupColumn("Toward 25% cap");
        ImGui::TableSetupColumn("Value");
        tableHeaders();
        for (const auto& entry : registry.getHolders()) {
            uint64_t balance = book.getBalance(entry.first);
            if (balance == 0) continue;                                    // hide empty accounts
            ImGui::TableNextRow();
            ImGui::TableNextColumn(); ImGui::TextColored(ACCENT, "%s", entry.first.c_str());
                                      ImGui::SameLine(); ImGui::TextUnformatted(entry.second.name.c_str());
            ImGui::TableNextColumn(); ImGui::Text("%llu", static_cast<unsigned long long>(balance));
            ImGui::TableNextColumn(); ImGui::TextUnformatted(ownershipPercent(balance, asset.maxSupply).c_str());
            ImGui::TableNextColumn();
            // Bar turns red once a holder is within 20% of the ownership cap.
            ImGui::Dummy(ImVec2(0, 4));
            slimBar(static_cast<float>(balance) / capTokens, balance * 5 >= capTokens * 4 ? RED : ACCENT, 8);
            ImGui::TableNextColumn(); ImGui::TextUnformatted(money(balance * asset.priceCents).c_str());
        }
        ImGui::EndTable();
    }
    endCard();

    ImGui::SameLine(0, 20);
    beginCard("summary", ImVec2(0, height));
    heading("Supply");
    ImGui::ProgressBar(static_cast<float>(minted) / static_cast<float>(asset.maxSupply), ImVec2(-FLT_MIN, 0),
                       (std::to_string(minted) + " / " + std::to_string(asset.maxSupply)).c_str());
    keyValue("Value issued", money(minted * asset.priceCents) + " of " + money(asset.valuationCents()));
    keyValue("Unsold", std::to_string(asset.maxSupply - minted) + " tokens");

    heading("Invariant");
    // 'minted' is the sum of balances; compare it against the ledger's own mint counter,
    // which is tracked independently in Ledger::mint().
    const uint64_t counted = book.totalMinted();
    const bool ok = (minted == counted);
    badge(ok ? "HOLDS" : "BROKEN", ok ? GREEN : RED);
    ImGui::SameLine();
    ImGui::TextColored(ok ? WHITE : RED, "Sum of balances = %llu tokens",
                       static_cast<unsigned long long>(minted));
    ImGui::TextColored(ok ? GREY : RED, "Ledger total minted = %llu tokens",
                       static_cast<unsigned long long>(counted));

    heading("Transfers");
    keyValue("Settled",  std::to_string(g_settled),  GREEN);
    keyValue("Rejected", std::to_string(g_rejected), RED);

    std::map<std::string, int> failsByEvent;                               // e.g. "KYC Rule" -> 2
    for (const AuditEntry& e : audit.getEntries())
        if (!entryPassed(e)) failsByEvent[entryEvent(e)]++;

    ImGui::Dummy(ImVec2(0, 4));
    if (ImGui::BeginTable("fails", 2, TABLE_FLAGS)) {
        ImGui::TableSetupColumn("Failed check");
        ImGui::TableSetupColumn("Count", ImGuiTableColumnFlags_WidthFixed, 60);
        tableHeaders();
        for (const auto& f : failsByEvent) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn(); ImGui::TextUnformatted(f.first.c_str());
            ImGui::TableNextColumn(); ImGui::TextColored(RED, "%d", f.second);
        }
        ImGui::EndTable();
    }
    endCard();
}

// ===========================================================================
// TAB 7 — ASSETS   (add an asset; pick which one every other page works on)
//         Tab 6, On-Chain, is drawOnChainSettings() in OnChainPanel.cpp.
// ===========================================================================

void drawAssetsTab(AssetBook& assets, int& activeAsset, Database& db, OnChainBridge& bridge,
                   const HolderRegistry& registry, const std::set<std::string>& allowed) {
    static char   name[96]     = "";
    static char   symbol[16]   = "";
    static int    typeIndex    = 0;
    static int    supply       = 1000;
    static double priceDollars = 10.0;
    static char   contract[64] = "";
    static std::string status;
    static bool   createOnChain = true;           // the "Create its token on Sepolia" checkbox
    static std::future<ChainResult> tokenJob;     // the factory call, running in the background
    static Asset  pendingAsset;                   // the asset waiting for its token
    static bool   creating = false;

    const float height = fillHeight();
    const std::vector<AssetType>& types = allAssetTypes();

    // Left card: the form.
    beginCard("asset_form", ImVec2(400, height));
    heading("Add an asset");
    fieldLabel("Name");
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::InputTextWithHint("##asset_name", "e.g. 1 kg gold bar, vault 7", name, sizeof(name));

    fieldLabel("Symbol (2-10 capital letters or digits)");
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::InputTextWithHint("##asset_symbol", "e.g. GOLD", symbol, sizeof(symbol),
                             ImGuiInputTextFlags_CharsUppercase | ImGuiInputTextFlags_CharsNoBlank);

    fieldLabel("Type");
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::BeginCombo("##asset_type", displayName(types[typeIndex]).c_str())) {
        for (int i = 0; i < static_cast<int>(types.size()); i++)
            if (ImGui::Selectable(displayName(types[i]).c_str(), i == typeIndex)) typeIndex = i;
        ImGui::EndCombo();
    }

    fieldLabel("Total tokens");
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::InputInt("##asset_supply", &supply, 100, 1000);
    if (supply < 0) supply = 0;

    fieldLabel("Price per token ($)");
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::InputDouble("##asset_price", &priceDollars, 1.0, 10.0, "%.2f");
    if (priceDollars < 0) priceDollars = 0;

    // Either the factory creates the token, or (box unticked) paste an existing contract, like MAPLE's.
    const std::string factoryProblem = bridge.factoryProblem();
    ImGui::BeginDisabled(!factoryProblem.empty());
    ImGui::Checkbox("Create its token on Sepolia", &createOnChain);
    ImGui::EndDisabled();
    const bool useFactory = factoryProblem.empty() && createOnChain;
    if (!factoryProblem.empty())
        ImGui::TextColored(GREY, "Token factory unavailable: %s", factoryProblem.c_str());
    if (!useFactory) {
        fieldLabel("Existing token contract (optional)");
        ImGui::SetNextItemWidth(-FLT_MIN);
        ImGui::InputTextWithHint("##asset_contract", "0x... (leave empty for off-chain only)", contract,
                                 sizeof(contract), ImGuiInputTextFlags_CharsNoBlank);
    }

    // Live preview of the asset's total value.
    const uint64_t priceCents = static_cast<uint64_t>(priceDollars * 100.0 + 0.5);   // round to the nearest cent
    ImGui::Dummy(ImVec2(0, 2));
    keyValue("Asset value", money(static_cast<uint64_t>(supply) * priceCents), WHITE);
    ImGui::Dummy(ImVec2(0, 4));

    ImGui::BeginDisabled(creating);                    // one token at a time
    bool clicked = primaryButton(useFactory ? "Add asset and create token" : "Add asset");
    ImGui::EndDisabled();

    if (clicked) {
        Asset a;
        a.id              = symbol;                    // the symbol is unique, so it doubles as the ID
        a.name            = name;
        a.symbol          = symbol;
        a.type            = types[typeIndex];
        a.maxSupply       = static_cast<uint64_t>(supply);
        a.priceCents      = priceCents;
        a.contractAddress = useFactory ? "" : contract;   // the factory fills it in later

        std::string problem = checkNewAsset(a, assets);   // check BEFORE spending gas on a token
        if (!problem.empty()) {
            status = problem;
        } else if (useFactory) {
            pendingAsset = a;
            creating     = true;
            status       = "Creating the " + a.symbol + " token on Sepolia (about 15 seconds)...";
            // a is copied into the thread; the bridge lives in main() until the app quits.
            tokenJob = std::async(std::launch::async, [&bridge, a]() {
                return bridge.createAssetToken(a.name, a.symbol, a.maxSupply);
            });
        } else if (addNewAsset(a, assets, db, status)) {   // DATABASE first, then ENGINE
            activeAsset = static_cast<int>(assets.assets().size()) - 1;   // switch to the new asset
            if (!a.contractAddress.empty())                                  // an existing token was pasted in
                status += whitelistAssetHolders(bridge, registry, assets, allowed, a.id);   // CHAIN (background)
            name[0] = '\0'; symbol[0] = '\0'; contract[0] = '\0';
        }
    }

    // Checked once per frame: has the factory finished?
    if (creating && tokenJob.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        ChainResult result = tokenJob.get();
        creating = false;
        if (!result.ok) {
            status = "Token not created: " + result.error + " - nothing was added.";
        } else {
            pendingAsset.contractAddress = result.tokenAddress;            // the address, filled in for you
            if (addNewAsset(pendingAsset, assets, db, status)) {
                activeAsset = static_cast<int>(assets.assets().size()) - 1;
                status += whitelistAssetHolders(bridge, registry, assets, allowed, pendingAsset.id);   // CHAIN
                name[0] = '\0'; symbol[0] = '\0'; contract[0] = '\0';
            }
        }
    }
    if (!status.empty()) ImGui::TextColored(ACCENT, "%s", status.c_str());
    endCard();

    // Right card: every asset, with a button to make it the active one.
    ImGui::SameLine(0, 20);
    beginCard("asset_table", ImVec2(0, height));
    heading(("Assets (" + std::to_string(assets.assets().size()) + ")").c_str());
    if (ImGui::BeginTable("assets", 8, TABLE_FLAGS | ImGuiTableFlags_ScrollY)) {
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn("Symbol");
        ImGui::TableSetupColumn("Name");
        ImGui::TableSetupColumn("Type");
        ImGui::TableSetupColumn("Minted");
        ImGui::TableSetupColumn("Price");
        ImGui::TableSetupColumn("Value");
        ImGui::TableSetupColumn("On-chain");
        ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, 110);
        tableHeaders();

        const auto& list = assets.assets();
        for (int i = 0; i < static_cast<int>(list.size()); i++) {
            const Asset& a = list[i];
            const Ledger* book = assets.ledger(a.id);
            const uint64_t minted = book ? book->totalMinted() : 0;

            ImGui::TableNextRow();
            ImGui::PushID(i);
            ImGui::TableNextColumn(); ImGui::TextColored(ACCENT, "%s", a.symbol.c_str());
            ImGui::TableNextColumn(); ImGui::TextUnformatted(a.name.c_str());
            ImGui::TableNextColumn(); ImGui::TextUnformatted(displayName(a.type).c_str());
            ImGui::TableNextColumn(); ImGui::Text("%llu / %llu", static_cast<unsigned long long>(minted),
                                                  static_cast<unsigned long long>(a.maxSupply));
            ImGui::TableNextColumn(); ImGui::TextUnformatted(money(a.priceCents).c_str());
            ImGui::TableNextColumn(); ImGui::TextUnformatted(money(a.valuationCents()).c_str());
            ImGui::TableNextColumn();
            if (a.contractAddress.empty()) ImGui::TextColored(GREY, "-");
            else                           badge("Contract", GREEN);
            ImGui::TableNextColumn();
            if (i == activeAsset)                           badge("Active", ACCENT);
            else if (secondaryButton("Make active"))        activeAsset = i;
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    endCard();
}
