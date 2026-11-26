//
//  main.cpp
//  RWA GUI
//
//  The Draza desktop app: a GLFW + OpenGL 3 window running Dear ImGui.
//  Loads everything from the database, then draws the active page every frame.
//  Based on Dear ImGui's example_glfw_opengl3 (https://dearimgui.com/getting-started).
//

#include "common.h"
#include "Asset.h"
#include "Audit.h"
#include "ComplianceRuleEngine.h"
#include "CustodyModule.h"
#include "Database.h"
#include "Email.h"
#include "GuiTabs.h"
#include "HolderRegistry.h"
#include "JurisdictionRule.h"
#include "KYCRule.h"
#include "Ledger.h"
#include "LockupRule.h"
#include "OnChainBridge.h"
#include "OnChainPanel.h"
#include "OwnershipCapRule.h"
#include "TransferCoordinator.h"
#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"
#include <stdio.h>
#if defined(IMGUI_IMPL_OPENGL_ES2)
#include <GLES2/gl2.h>
#endif
#include <GLFW/glfw3.h> // Will drag system OpenGL headers

static void glfw_error_callback(int error, const char* description)
{
    fprintf(stderr, "GLFW Error %d: %s\n", error, description);
}

int main(int, char**)
{
    // ======================================================================
    // Window and Dear ImGui setup
    // ======================================================================

    glfwSetErrorCallback(glfw_error_callback);
    if (!glfwInit())
        return 1;

    // Select GL version + let the backend select a GLSL version
    const char* glsl_version = nullptr;
#if defined(IMGUI_IMPL_OPENGL_ES2)
    // GL ES 2.0 + GLSL 100 (WebGL 1.0)
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 2);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 0);
    glfwWindowHint(GLFW_CLIENT_API, GLFW_OPENGL_ES_API);
#elif defined(IMGUI_IMPL_OPENGL_ES3)
    // GL ES 3.0 + GLSL 300 es (WebGL 2.0)
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 0);
    glfwWindowHint(GLFW_CLIENT_API, GLFW_OPENGL_ES_API);
#elif defined(__APPLE__)
    // GL 3.2 + generally GLSL 150
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 2);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);  // 3.2+ only
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);            // Required on Mac
#else
    // GL 3.0 + generally GLSL 130
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 0);
#endif

    // Create window with graphics context
    float main_scale = ImGui_ImplGlfw_GetContentScaleForMonitor(glfwGetPrimaryMonitor()); // Valid on GLFW 3.3+ only
    GLFWwindow* window = glfwCreateWindow((int)(1280 * main_scale), (int)(800 * main_scale), "Draza - RWA Compliance", nullptr, nullptr);
    if (window == nullptr)
        return 1;
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1); // Enable vsync

    // Setup Dear ImGui context
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO(); (void)io;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;     // Enable Keyboard Controls
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;      // Enable Gamepad Controls

    // Style and scaling
    ImGuiStyle& style = ImGui::GetStyle();
    applyTheme();                           // dark greys + blue accent (GuiTabs.cpp)
    style.FontSizeBase = 16.0f;
    style.ScaleAllSizes(main_scale);        // Bake a fixed style scale (changing it later requires resetting Style + calling this again)
    style.FontScaleDpi = main_scale;        // Set initial font scale

    // Setup Platform/Renderer backends
    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init(glsl_version);

    loadFonts();                            // Avenir Next regular + bold (falls back to the built-in font)

    // ======================================================================
    // App state: rules, then everything saved in the database
    // ======================================================================

    ImVec4 clear_color = ImVec4(0.071f, 0.078f, 0.094f, 1.00f);   // #121418, same as the page background
    int    page        = 0;                                         // nav bar: 0 Holders .. 6 Assets
    int    activeAsset = 0;                                         // position in assets.assets()

    HolderRegistry   registry;
    AssetBook        assets(registry);    // every asset, each with its own ledger
    Audit            audit;
    CustodyModule    custody;
    ComplianceEngine engine;
    Database         Data;
    Notifier         notifier;
    engine.addRule(std::make_unique<KYCRule>());
    // Permitted countries: loaded once, used by the Jurisdiction rule AND the on-chain whitelist,
    // so the contract approves exactly the holders the engine would.
    const std::set<std::string> allowed = Data.loadAllowedJurisdictions();
    engine.addRule(std::make_unique<JurisdictionRule>(allowed));
    engine.addRule(std::make_unique<LockupRule>());
    engine.addRule(std::make_unique<OwnershipCapRule>(2500));

    // Restore every saved holder so the GUI starts where it left off.
    int loadedHolders = Data.loadAllHoldersFromDb(registry);
    if (loadedHolders < 0) fprintf(stderr, "Warning: could not load holders from the database\n");

    // Then every asset: add() opens an account for each holder, then the saved balances and
    // history come back. AFTER the balances: restoring them adds placeholder "MINT" lines
    // that restoreHistory replaces.
    for (const Asset& a : Data.loadAssets()) {
        if (!assets.add(a)) { fprintf(stderr, "Warning: could not load asset %s\n", a.id.c_str()); continue; }
        Ledger& ledger = *assets.ledger(a.id);
        if (Data.loadHoldings(a.id, ledger) < 0) fprintf(stderr, "Warning: could not load %s balances\n", a.id.c_str());
        ledger.restoreHistory(Data.loadHistory(a.id));
    }
    if (assets.empty()) {
        // Database unreachable: keep the GUI usable with an in-memory asset (nothing is saved).
        fprintf(stderr, "Warning: no assets loaded from the database - using an unsaved placeholder\n");
        assets.add(Asset{"MAPLE1427", "1427 Maple St, Tulsa OK", "MAPLE", AssetType::Property, 1600, 5000, ""});
    }

    TransferCoordinator coord(registry, *assets.ledger(assets.assets()[0].id), engine, audit, custody);
    OnChainBridge bridge;
    // The On-chain switch is remembered between runs (the On-Chain page saves it when it changes).
    bridge.setEnabled(bridge.isConfigured() && Data.getSetting("onchain_enabled", "0") == "1");
    coord.setBridge(&bridge);
    coord.setDatabase(&Data);             // settled transfers are saved by the coordinator, not the tab

    // Restore the saved audit log, then save every new entry from here on.
    audit.restore(Data.loadAudit());
    audit.setDatabase(&Data);

    // Load the country list once; the Holders tab's dropdown reads from it every frame.
    std::vector<JurisdictionInfo> countries = Data.loadAllJurisdictions();
    if (countries.empty()) fprintf(stderr, "Warning: no jurisdictions loaded from the database\n");

    // ======================================================================
    // Main loop
    // ======================================================================

    while (!glfwWindowShouldClose(window))
    {
        glfwPollEvents();
        if (glfwGetWindowAttrib(window, GLFW_ICONIFIED) != 0)
        {
            ImGui_ImplGlfw_Sleep(10);
            continue;
        }

        // Start the Dear ImGui frame
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();

        // One full-window, borderless ImGui window holds the whole app.
        ImGui::SetNextWindowPos(ImVec2(0, 0));
        ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));   // nav bar runs edge to edge
        ImGui::Begin("Draza", nullptr,
                     ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
                     ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollbar |
                     ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoBringToFrontOnFocus);
        ImGui::PopStyleVar();

        // Page body: padded, scrolls if the window is small.
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(32, 20));
        ImGui::BeginChild("content", ImVec2(0, 0), ImGuiChildFlags_AlwaysUseWindowPadding);
        ImGui::PopStyleVar();

        // The active asset for this frame. A copy, because the Assets page may add an asset
        // (growing the list) while this frame is drawn. Its ledger pointer never moves.
        if (activeAsset < 0 || activeAsset >= static_cast<int>(assets.assets().size())) activeAsset = 0;
        const Asset asset = assets.assets()[activeAsset];
        Ledger& book = *assets.ledger(asset.id);
        coord.setActiveAsset(asset, book);

        drawPageHeader(page, asset);
        drawStatusStrip(registry, book, asset, audit);
        drawNavBar(page, assets, activeAsset);

        switch (page) {
            case 0: drawHoldersTab(registry, assets, book, asset, Data, countries, notifier, bridge, allowed); break;
            case 1: drawMintTab(registry, book, asset, Data, bridge, allowed);                                 break;
            case 2: drawTransferTab(registry, book, asset, coord, audit, notifier);                            break;
            case 3: drawAuditTab(audit);                                                                       break;
            case 4: drawReportsTab(registry, book, asset, audit);                                              break;
            case 5: drawOnChainSettings(bridge, registry, asset, assets, allowed, Data);                       break;
            case 6: drawAssetsTab(assets, activeAsset, Data, bridge, registry, allowed);                       break;
        }

        ImGui::EndChild();
        ImGui::End();

        // Rendering
        ImGui::Render();
        int display_w, display_h;
        glfwGetFramebufferSize(window, &display_w, &display_h);
        glViewport(0, 0, display_w, display_h);
        glClearColor(clear_color.x * clear_color.w, clear_color.y * clear_color.w, clear_color.z * clear_color.w, clear_color.w);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

        glfwSwapBuffers(window);
    }

    // Cleanup
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();

    glfwDestroyWindow(window);
    glfwTerminate();

    return 0;
}
