//
//  GuiTabs.h
//  RWA GUI
//
//  One function per tab. main.cpp calls these inside the window loop.
//
#pragma once
#include "HolderRegistry.h"
#include "Ledger.h"
#include "Audit.h"
#include "Database.h"
#include "Transfercoordinator.h"
#include "Email.h"
#include "Audit.h"



// Look & feel: Midnight Blue / Royal Blue / Burgundy theme. Call applyTheme() once after
// CreateContext() (before ScaleAllSizes), and loadFonts() once before the first frame.
void applyTheme();
void loadFonts();

// Top navigation bar (replaces the tab bar). 'page' is 0..4 = Holders, Mint, Transfer, Audit, Reports.
void drawNavBar(int& page);

// Big title + subtitle at the top of the current page.
void drawPageHeader(int page);

// The row of key-number cards at the top of every page (asset, minted, holders, transfers).
void drawStatusStrip(HolderRegistry& registry, Ledger& book, Audit& audit);


// Holders tab: register a new holder, and list everyone with their balance.
// countries = every row of the jurisdiction table, loaded once in main.cpp.
// Every new holder must verify an email with a 6-digit code before they can be registered;
// existing holders can add one too. New holders and emails are saved to the database.
void drawHoldersTab(HolderRegistry& registry, Ledger& book, Database& db,
                    const std::vector<JurisdictionInfo>& countries, Notifier& notifier);



// Tab 2: turn dollars into tokens and mint them. Successful mints are saved to the database.
void drawMintTab(HolderRegistry& registry, Ledger& book, Database& db);

// Tab 3: send a transfer through the coordinator and show every check.
// Settled transfers are saved to the database. Holders with a verified email get a receipt
// (sender) or confirmation (receiver); a rejected transfer emails the sender the reasons.
void drawTransferTab(HolderRegistry& registry, Ledger& book, TransferCoordinator& coord, Audit& audit,
                     Database& db, Notifier& notifier);

// Tab 4: the audit log, with a holder filter and a "failures only" switch.
void drawAuditTab(Audit& audit);

// Tab 5: cap table, supply, invariant check, transfer summary.
void drawReportsTab(HolderRegistry& registry, Ledger& book, Audit& audit);

// Next tabs follow the same pattern, e.g.:

// void drawMintTab(HolderRegistry& registry, Ledger& book);
// void drawTransferTab(HolderRegistry& registry, TransferCoordinator& coord, Audit& audit);


