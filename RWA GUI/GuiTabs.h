//
//  GuiTabs.h
//  RWA GUI
//
//  One function per page. main.cpp calls these inside the window loop.
//  'asset' is the active asset (picked in the nav bar) and 'book' is that asset's ledger.
//  The On-Chain page is in OnChainPanel.h.
//

#pragma once
#include "Asset.h"
#include "Audit.h"
#include "Database.h"
#include "Email.h"
#include "HolderRegistry.h"
#include "Ledger.h"
#include "OnChainBridge.h"
#include "TransferCoordinator.h"
#include <chrono>
#include <future>
#include <set>

// ---- Look and feel ----

// Neutral dark greys with one blue accent. Call applyTheme() once after
// CreateContext() (before ScaleAllSizes), and loadFonts() once before the first frame.
void applyTheme();
void loadFonts();

// ---- Shared page chrome ----

// Top navigation bar. 'page' is 0..6 = Holders, Mint, Transfer, Audit, Reports, On-Chain, Assets.
// The dropdown on the right sets 'activeAsset' (a position in assets.assets()).
void drawNavBar(int& page, const AssetBook& assets, int& activeAsset);

// Big title + subtitle at the top of the current page.
void drawPageHeader(int page, const Asset& asset);

// The row of key-number cards at the top of every page (asset, minted, holders, transfers).
void drawStatusStrip(HolderRegistry& registry, Ledger& book, const Asset& asset, Audit& audit);

// ---- Pages, in nav-bar order ----

// Holders: register a new holder, and list everyone with their balance of the active asset.
// countries = every row of the jurisdiction table, loaded once in main.cpp.
// Every new holder must verify an email with a 6-digit code before they can be registered;
// existing holders can add one too. New holders get an account in every asset's ledger.
// With on-chain on, a holder's wallet is whitelisted on every asset token if they're approved
// (KYC verified and their country is in 'allowed', the permitted jurisdictions).
void drawHoldersTab(HolderRegistry& registry, AssetBook& assets, Ledger& book, const Asset& asset, Database& db,
                    const std::vector<JurisdictionInfo>& countries, Notifier& notifier,
                    OnChainBridge& bridge, const std::set<std::string>& allowed);

// Mint: turn dollars into tokens of the active asset and mint them. Saved to the database first.
// With on-chain on, the tokens are minted on the asset's token first (to the holder's wallet),
// and only recorded once that's in a block.
void drawMintTab(HolderRegistry& registry, Ledger& book, const Asset& asset, Database& db,
                 OnChainBridge& bridge, const std::set<std::string>& allowed);

// Transfer: send a transfer of the active asset through the coordinator and show every check.
// The coordinator saves settled transfers. Holders with a verified email get a receipt
// (sender) or confirmation (receiver); a rejected transfer emails the sender the reasons.
void drawTransferTab(HolderRegistry& registry, Ledger& book, const Asset& asset, TransferCoordinator& coord,
                     Audit& audit, Notifier& notifier);

// Audit: the audit log, with a holder filter and a "failures only" switch.
void drawAuditTab(Audit& audit);

// Reports: the active asset's cap table, supply, invariant check, transfer summary.
void drawReportsTab(HolderRegistry& registry, Ledger& book, const Asset& asset, Audit& audit);

// Assets: add an asset (saved to the database) and choose the active one.
// With RWA_FACTORY_ADDRESS set, adding an asset can also create its token on Sepolia;
// with on-chain on, approved holders are then whitelisted on it.
void drawAssetsTab(AssetBook& assets, int& activeAsset, Database& db, OnChainBridge& bridge,
                   const HolderRegistry& registry, const std::set<std::string>& allowed);
