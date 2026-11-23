//
//  main.cpp  —  FINAL TEST: every module, then the whole system end to end
//  RWA Tokenization
//
//  Each CHECK prints PASS or FAIL. The last line tells you how many passed.
//  If a FAIL appears, the message names the module and what it expected.
//

#include "common.h"
#include "Holder.h"
#include "HolderRegistry.h"
#include "Ledger.h"
#include "Audit.h"
#include "TransferRequest.h"
#include "CustodyModule.h"
#include "ComplianceRule.h"
#include "KYCRule.h"
#include "JurisdictionRule.h"
#include "LockupRule.h"
#include "OwnershipCapRule.h"
#include "ComplianceRuleEngine.h"
#include "TransferCoordinator.h"
#include "simulation.h"


Holder makeHolder(const std::string& name, bool kyc, const std::string& country, time_t lockupEnd) {
    Holder h;
    h.name = name;
    h.KYCVerified = kyc;
    h.jurisdictionCode = country;
    h.lockupEndDate = lockupEnd;
    return h;            // id left empty -> the registry generates it
}


int main() {
    
    
    
    // --- Allowed and unlocked: these can trade freely ---
    
    HolderRegistry register_;
    register_.IdNum(1);
    register_.IdChar('A');
    std::vector<Holder> investors;
    std::string User0 = register_.addHolder(makeHolder("Ubaid Khan", true, "PK", 0));
    std::string User2  = register_.addHolder(makeHolder("Humzah Gill",     true,  "GB", 0));
    std::string User3  = register_.addHolder(makeHolder("Nabah Durani",     true,  "AE", 0));
    std::string User4  = register_.addHolder(makeHolder("Fraz Javed",    true,  "US", 0));
    std::string User5  = register_.addHolder(makeHolder("Bilal Javed",   true,  "GB", 0));
    std::string User6  = register_.addHolder(makeHolder("Maheen Riaz",     true,  "US", 0));
    
    runSimulation();
    
   
}
    /*1. The sample holders. Make a std::vector<Holder> in main with about 10–15 investors (fake names). Give them a mix:
    
    mostly US/GB/AE and verified, so most transfers work
    1–2 in a blocked country (DE, CN…)
    1–2 not KYC-verified
    2–3 still in their lock-up period (now + some days)

    2. Onboard them in a loop. For each holder: addHolder → save the returned ID → openAccount. Store the IDs in a std::vector<std::string> so you can refer to them by position.

    3. Mint. Pick an investment for each person in dollars, then convert: tokens = cents ÷ pricePerUnit (5000). That’s the “how money becomes tokens” story your professor asked about at the midterm. Keep each investor at or under 400, and the total under 1,600.

    4. Transactions. Make a list of transfers (from index, to index, amount), and loop over it calling coord.submit(...). Count how many settled and how many were rejected.

    5. A summary report, printed at the end:

    each holder: ID, name, balance, and % ownership (balance × 100 ÷ 1600)
    total minted vs 1,600, and confirm the invariant
    settled vs rejected counts
    audit.printALL()

    That summary is also the start of your reporting system, which your professor asked for.

    */
