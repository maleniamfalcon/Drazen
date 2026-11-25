//
//  GuiTabs.h
//  RWA GUI
//
//  One function per tab. main.cpp calls these inside the window loop.
//  'asset' is the active asset (picked in the nav bar) and 'book' is that asset's ledger.
//
#pragma once
#include "Asset.h"
#include "HolderRegistry.h"
#include "Ledger.h"
#include "Audit.h"
#include "Database.h"
#include "TransferCoordinator.h"
#include "Email.h"
#include "OnChainBridge.h"
#include <chrono>
#include <future>



// Look & feel: neutral dark greys with one blue accent. Call applyTheme() once after
// CreateContext() (before ScaleAllSizes), and loadFonts() once before the first frame.
void applyTheme();
void loadFonts();

// Top navigation bar. 'page' is 0..6 = Holders, Mint, Transfer, Audit, Reports, On-Chain, Assets.
// The dropdown on the right sets 'activeAsset' (a position in assets.assets()).
void drawNavBar(int& page, const AssetBook& assets, int& activeAsset);

// Big title + subtitle at the top of the current page.
void drawPageHeader(int page, const Asset& asset);

// The row of key-number cards at the top of every page (asset, minted, holders, transfers).
void drawStatusStrip(HolderRegistry& registry, Ledger& book, const Asset& asset, Audit& audit);


// Holders tab: register a new holder, and list everyone with their balance of the active asset.
// countries = every row of the jurisdiction table, loaded once in main.cpp.
// Every new holder must verify an email with a 6-digit code before they can be registered;
// existing holders can add one too. New holders get an account in every asset's ledger.
void drawHoldersTab(HolderRegistry& registry, AssetBook& assets, Ledger& book, const Asset& asset, Database& db,
                    const std::vector<JurisdictionInfo>& countries, Notifier& notifier);

// Tab 2: turn dollars into tokens of the active asset and mint them. Saved to the database first.
void drawMintTab(HolderRegistry& registry, Ledger& book, const Asset& asset, Database& db);

// Tab 3: send a transfer of the active asset through the coordinator and show every check.
// The coordinator saves settled transfers. Holders with a verified email get a receipt
// (sender) or confirmation (receiver); a rejected transfer emails the sender the reasons.
void drawTransferTab(HolderRegistry& registry, Ledger& book, const Asset& asset, TransferCoordinator& coord,
                     Audit& audit, Notifier& notifier);

// Tab 4: the audit log, with a holder filter and a "failures only" switch.
void drawAuditTab(Audit& audit);

// Tab 5: the active asset's cap table, supply, invariant check, transfer summary.
void drawReportsTab(HolderRegistry& registry, Ledger& book, const Asset& asset, Audit& audit);

// Tab 7: add an asset (saved to the database) and choose the active one.
// With RWA_FACTORY_ADDRESS set, adding an asset can also create its token on Sepolia.
void drawAssetsTab(AssetBook& assets, int& activeAsset, Database& db, OnChainBridge& bridge);
