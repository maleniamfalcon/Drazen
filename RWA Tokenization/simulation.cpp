//
//  simulation.cpp
//  RWA Tokenization
//
//  Created by Ubaid Khan on 11/11/26.
//

//
//  simulation.cpp
//  RWA Tokenization
//
//  Created by Ubaid Khan on 11/11/26.
//

//
//  simulation.h
//  RWA Tokenization
//
//  Created by Ubaid Khan on 11/11/26.
//

//
//  Simulation.cpp
//  RWA Tokenization
//
//  1427 Maple St, Tulsa OK — $80,000 property, 1,600 tokens at $50 each.
//  Steps: register investors -> convert dollars to tokens and mint ->
//         run a batch of transfers through the coordinator -> print a summary.
//
#include "simulation.h"
#include "common.h"
#include "Holder.h"
#include "HolderRegistry.h"
#include "Ledger.h"
#include "Audit.h"
#include "CustodyModule.h"
#include "KYCRule.h"
#include "JurisdictionRule.h"
#include "LockupRule.h"
#include "OwnershipCapRule.h"
#include "ComplianceRuleEngine.h"
#include "TransferCoordinator.h"
#include "Database.h"

namespace {

// ---------- the asset ----------
const uint64_t MAX_SUPPLY      = 1600;   // tokens
const uint64_t PRICE_PER_TOKEN = 5000;   // cents ($50)
const long     DAY             = 86400;  // seconds

// ---------- one sample investor ----------
struct SampleInvestor {
    std::string name;
    bool        kyc;
    std::string country;
    int         lockupDaysLeft;     // 0 = not locked
    uint64_t    investmentCents;    // what they paid; 0 = hasn't bought yet
};

// ---------- one sample transfer ----------
struct SampleTransfer {
    int         from;               // index into the investor list (-1 = unknown holder)
    int         to;
    uint64_t    amount;             // tokens
    bool        expectSettled;
    std::string why;                // what this transfer demonstrates
};

std::string money(uint64_t cents) {
    std::ostringstream out;
    out << "$" << cents / 100 << "." << std::setw(2) << std::setfill('0') << cents % 100;
    return out.str();
}

std::string percent(uint64_t balance) {
    uint64_t bps = balance * 10000 / MAX_SUPPLY;   // basis points: integer maths only
    std::ostringstream out;
    out << bps / 100 << "." << std::setw(2) << std::setfill('0') << bps % 100 << "%";
    return out.str();
}

} // namespace

void runSimulation() {
    const time_t now = time(nullptr);

    // =====================================================================
    // SAMPLE INVESTORS — replace this table with your own sample users.
    // Keep a mix: verified / unverified, allowed / blocked countries,
    // locked / unlocked, so every rule gets exercised.
    // =====================================================================
    std::vector<SampleInvestor> investors = {
        //  name             KYC    country lock  investment (cents)
        {"Aisha Rahman",     true,  "US",   0,    1750000},   // $17,500
        {"Omar Siddiq",      true,  "GB",   0,     500000},   // $5,000
        {"Yusuf Karim",      true,  "US",   30,   1500000},   // $15,000, bought last week
        {"Fatima Haddad",    true,  "AE",   0,    1000000},   // $10,000
        {"James Carter",     true,  "US",   0,     752000},   // $7,520 -> $20 refunded
        {"Priya Nair",       true,  "GB",   0,     400000},   // $4,000
        {"Noah Bennett",     true,  "US",   90,    600000},   // $6,000, still locked
        {"Layla Mansour",    true,  "AE",   0,     250000},   // $2,500
        {"Lena Vogel",       true,  "DE",   0,          0},   // blocked country
        {"Wei Zhang",        true,  "CN",   0,          0},   // blocked country
        {"Sam Ortiz",        false, "US",   0,          0},   // KYC not complete
        {"Grace Okafor",     true,  "GB",   0,          0},   // buys in step 2b
    };

    // ---------- the system ----------
    // Permitted jurisdictions come from the database's jurisdiction table.
    Database db;
    std::set<std::string> allowedJurisdictions = db.loadAllowedJurisdictions();
    if (allowedJurisdictions.empty())
        std::cerr << "WARNING: no permitted jurisdictions loaded - every transfer will be rejected\n";

    HolderRegistry   registry;
    Ledger           book(registry, 1600);
    Audit            audit;
    CustodyModule    custody;
    ComplianceEngine engine;
    engine.addRule(std::make_unique<KYCRule>());
    engine.addRule(std::make_unique<JurisdictionRule>(allowedJurisdictions));
    engine.addRule(std::make_unique<LockupRule>());
    engine.addRule(std::make_unique<OwnershipCapRule>(2500));
    TransferCoordinator coord(registry, book, engine, audit, custody);

    std::cout << "\n############################################################\n";
    std::cout << "  SIMULATION: 1427 Maple St, Tulsa OK\n";
    std::cout << "  Valuation $80,000  |  " << MAX_SUPPLY << " tokens at " << money(PRICE_PER_TOKEN) << "\n";
    std::cout << "############################################################\n";

    // =====================================================================
    // 1. Register investors and open their accounts
    // =====================================================================
    std::cout << "\n--- 1. Onboarding ---\n";
    std::vector<std::string> ids;
    for (const auto& inv : investors) {
        Holder h;
        h.name             = inv.name;
        h.KYCVerified      = inv.kyc;
        h.jurisdictionCode = inv.country;
        h.lockupEndDate    = inv.lockupDaysLeft > 0 ? now + inv.lockupDaysLeft * DAY : 0;

        std::string id = registry.addHolder(h);
        book.openAccount(id);
        ids.push_back(id);

        std::cout << "  " << id << "  " << std::left << std::setw(16) << inv.name << std::right
                  << inv.country << "  KYC " << (inv.kyc ? "yes" : "NO ")
                  << (inv.lockupDaysLeft > 0 ? "  locked " + std::to_string(inv.lockupDaysLeft) + " days" : "")
                  << "\n";
    }

    // =====================================================================
    // 2. Purchases: dollars -> tokens -> mint
    //    tokens = investment / price   (integer division)
    //    refund = investment % price   (the cents that don't buy a whole token)
    // =====================================================================
    std::cout << "\n--- 2. Purchases (dollars -> tokens) ---\n";
    uint64_t totalMinted = 0;
    auto buy = [&](size_t i, uint64_t cents) {
        uint64_t tokens = cents / PRICE_PER_TOKEN;
        uint64_t refund = cents % PRICE_PER_TOKEN;
        bool ok = book.mint(ids[i], tokens);
        if (ok) totalMinted += tokens;
        std::cout << "  " << ids[i] << "  pays " << std::setw(10) << money(cents)
                  << "  -> " << std::setw(4) << tokens << " tokens";
        if (refund) std::cout << "  (refund " << money(refund) << ")";
        std::cout << (ok ? "  MINTED" : "  REFUSED: would exceed the 1,600-token supply") << "\n";
    };
    for (size_t i = 0; i < investors.size(); i++)
        if (investors[i].investmentCents > 0) buy(i, investors[i].investmentCents);

    // 2b. A late buyer: the first order is too big for what's left, the second fits.
    std::cout << "  -- late buyer --\n";
    buy(11, 1500000);   // Grace wants $15,000 = 300 tokens, only 250 left -> refused
    buy(11, 1000000);   // Grace buys $10,000 = 200 tokens instead

    // =====================================================================
    // 3. Transfers through the coordinator
    // =====================================================================
    std::vector<SampleTransfer> transfers = {
        { 0,  1,  50, true,  "ordinary sale between verified US and GB investors"},
        { 3,  5,  40, true,  "AE -> GB, both allowed"},
        { 4,  7,  30, true,  "US -> AE"},
        { 1, 11,  25, true,  "GB -> GB"},
        { 0, 10,  10, false, "KYC: Sam hasn't finished verification"},
        { 3,  8,  20, false, "Jurisdiction: Lena is in DE"},
        { 5,  9,  10, false, "Jurisdiction: Wei is in CN"},
        { 2,  4,  50, false, "Lock-Up: Yusuf bought last week"},
        { 6,  7,  10, false, "Lock-Up: Noah locked 90 more days"},
        {11,  0, 120, false, "Ownership Cap: Aisha 300 + 120 = 420 > 400"},
        { 7,  1, 500, false, "Balance: Layla only has 80"},
        { 0, -1,   5, false, "Unknown holder ID"},
        {11,  3, 100, true,  "GB -> AE"},
        { 5,  0, 100, true,  "Ownership Cap edge: Aisha 300 + 100 = exactly 400, allowed"},
        { 4,  5,   0, false, "Zero tokens: rules pass, ledger refuses, hold cancelled"},
        { 1,  1,  10, false, "Self-transfer: ledger refuses, hold cancelled"},
    };

    std::cout << "\n--- 3. Transfers ---\n";
    int settled = 0, rejected = 0, asExpected = 0;
    for (size_t n = 0; n < transfers.size(); n++) {
        const auto& t = transfers[n];
        std::string from = ids[t.from];
        std::string to   = t.to >= 0 ? ids[t.to] : "Z9999";

        bool ok = coord.submit(from, to, t.amount);
        ok ? settled++ : rejected++;
        if (ok == t.expectSettled) asExpected++;

        std::cout << "  #" << std::setw(2) << n + 1 << "  " << from << " -> " << to
                  << "  " << std::setw(3) << t.amount << "   "
                  << (ok ? "SETTLED " : "REJECTED") << "   " << t.why
                  << (ok == t.expectSettled ? "" : "   <-- UNEXPECTED") << "\n";
    }

    // =====================================================================
    // 4. Summary
    // =====================================================================
    std::cout << "\n--- 4. Cap table after trading ---\n";
    uint64_t sum = 0;
    for (size_t i = 0; i < ids.size(); i++) {
        uint64_t bal = book.getBalance(ids[i]);
        sum += bal;
        if (bal == 0) continue;
        std::cout << "  " << ids[i] << "  " << std::left << std::setw(16) << investors[i].name << std::right
                  << std::setw(5) << bal << " tokens  " << std::setw(7) << percent(bal)
                  << "  worth " << money(bal * PRICE_PER_TOKEN) << "\n";
    }

    std::cout << "\n--- Results ---\n";
    std::cout << "  Transfers:  " << settled << " settled, " << rejected << " rejected  ("
              << asExpected << "/" << transfers.size() << " as expected)\n";
    std::cout << "  Supply:     " << totalMinted << " of " << MAX_SUPPLY << " tokens issued ("
              << MAX_SUPPLY - totalMinted << " unsold)\n";
    std::cout << "  Invariant:  sum of balances = " << sum << "  ->  "
              << (sum == totalMinted ? "OK (matches " + std::to_string(totalMinted) + " minted)" : "MISMATCH") << "\n";
    std::cout << "  Audit log:  " << audit.getEntries().size() << " entries\n";

    std::cout << "\n--- Audit log ---\n";
    audit.printAll();
}
