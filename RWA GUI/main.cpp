// Dear ImGui: standalone example application for GLFW + OpenGL 3, using programmable pipeline
// (GLFW is a cross-platform general purpose library for handling windows, inputs, OpenGL/Vulkan/Metal graphics context creation, etc.)

// Learn about Dear ImGui:
// - FAQ                  https://dearimgui.com/faq
// - Getting Started      https://dearimgui.com/getting-started
// - Documentation        https://dearimgui.com/docs (same as your local docs/ folder).
// - Introduction, links and more at the top of imgui.cpp

#include "simulation.h"
#include "Database.h"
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
#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"
#include "GuiTabs.h"
#include <stdio.h>
#include "OnChainPanel.h"
#ifndef GL_SILENCE_DEPRECATION
#endif
#if defined(IMGUI_IMPL_OPENGL_ES2)
#include <GLES2/gl2.h>
#endif
#include <GLFW/glfw3.h> // Will drag system OpenGL headers

// [Win32] Our example includes a copy of glfw3.lib pre-compiled with VS2010 to maximize ease of testing and compatibility with old VS compilers.
// To link with VS2010-era libraries, VS2015+ requires linking with legacy_stdio_definitions.lib, which we do using this pragma.
// Your own project should not be affected, as you are likely to link with a newer binary of GLFW that is adequate for your version of Visual Studio.
#if defined(_MSC_VER) && (_MSC_VER >= 1900) && !defined(IMGUI_DISABLE_WIN32_FUNCTIONS)
#pragma comment(lib, "legacy_stdio_definitions")
#endif

// This example can also compile and run with Emscripten! See 'Makefile.emscripten' for details.
#ifdef __EMSCRIPTEN__
#include "../libs/emscripten/emscripten_mainloop_stub.h"
#endif

static void glfw_error_callback(int error, const char* description)
{
    fprintf(stderr, "GLFW Error %d: %s\n", error, description);
}

// Main code
int main(int, char**)
{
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
    //glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);  // 3.2+ only
    //glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);            // 3.0+ only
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

    // Setup Dear ImGui style
    ImGuiStyle& style = ImGui::GetStyle();
    applyTheme();                         // Midnight Blue / Royal Blue / Burgundy (GuiTabs.cpp)
    style.FontSizeBase = 16.0f;           // Default to 13.0f when unspecified, which allows crisp legacy font for non-4K screens.

    // Setup scaling
    style.ScaleAllSizes(main_scale);        // Bake a fixed style scale. (until we have a solution for dynamic style scaling, changing this requires resetting Style + calling this again)
    style.FontScaleDpi = main_scale;        // Set initial font scale. (in docking branch: using io.ConfigDpiScaleFonts=true automatically overrides this for every window depending on the current monitor)

    // Setup Platform/Renderer backends
    ImGui_ImplGlfw_InitForOpenGL(window, true);
#ifdef __EMSCRIPTEN__
    ImGui_ImplGlfw_InstallEmscriptenCallbacks(window, "#canvas");
#endif
    ImGui_ImplOpenGL3_Init(glsl_version);

    // Load Fonts
    // - If fonts are not explicitly loaded, Dear ImGui will select an embedded font: either AddFontDefaultVector() or AddFontDefaultBitmap().
    //   This selection is based on (style.FontSizeBase * style.FontScaleMain * style.FontScaleDpi) reaching a threshold.
    // - You can load multiple fonts and use ImGui::PushFont()/PopFont() to select them.
    // - If a file cannot be loaded, AddFont functions will return a nullptr. Please handle those errors in your code (e.g. use an assertion, display an error and quit).
    // - Read 'docs/FONTS.md' for more instructions and details.
    // - Use '#define IMGUI_ENABLE_FREETYPE' in your imconfig file to use FreeType for higher quality font rendering.
    // - Remember that in C/C++ if you want to include a backslash \ in a string literal you need to write a double backslash \\ !
    // - Our Emscripten build process allows embedding fonts to be accessible at runtime from the "fonts/" folder. See Makefile.emscripten for details.
    loadFonts();                          // Avenir Next regular + bold (falls back to the built-in font)
    //io.Fonts->AddFontDefaultVector();
    //io.Fonts->AddFontDefaultBitmap();
    //io.Fonts->AddFontFromFileTTF("c:\\Windows\\Fonts\\segoeui.ttf");
    //io.Fonts->AddFontFromFileTTF("../../misc/fonts/DroidSans.ttf");
    //io.Fonts->AddFontFromFileTTF("../../misc/fonts/Roboto-Medium.ttf");
    //io.Fonts->AddFontFromFileTTF("../../misc/fonts/Cousine-Regular.ttf");
    //ImFont* font = io.Fonts->AddFontFromFileTTF("c:\\Windows\\Fonts\\ArialUni.ttf");
    //IM_ASSERT(font != nullptr);

    // Our state
    ImVec4 clear_color = ImVec4(0.071f, 0.078f, 0.094f, 1.00f);   // #121418, same as the page background
    int    page        = 0;                                         // nav bar: 0 Holders .. 6 Assets
    int    activeAsset = 0;                                         // position in assets.assets()

    // Main loop
#ifdef __EMSCRIPTEN__
    // For an Emscripten build we are disabling file-system access, so let's not attempt to do a fopen() of the imgui.ini file.
    // You may manually call LoadIniSettingsFromMemory() to load settings from your own storage.
    io.IniFilename = nullptr;
    EMSCRIPTEN_MAINLOOP_BEGIN
#else
    
    HolderRegistry   registry;
    AssetBook        assets(registry);    // every asset, each with its own ledger
    Audit            audit;
    CustodyModule    custody;
    ComplianceEngine engine;
    Database         Data;
    Notifier         notifier;
    engine.addRule(std::make_unique<KYCRule>());
    engine.addRule(std::make_unique<JurisdictionRule>(Data.loadAllowedJurisdictions()));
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
    coord.setBridge(&bridge);
    coord.setDatabase(&Data);             // settled transfers are saved by the coordinator, not the tab

    // Restore the saved audit log, then save every new entry from here on.
    audit.restore(Data.loadAudit());      // yesterday's log back on screen
    audit.setDatabase(&Data);             // from now on, every entry is saved too

    // Load the country list once; the Holders tab's dropdown reads from it every frame.
    std::vector<JurisdictionInfo> countries = Data.loadAllJurisdictions();
    if (countries.empty()) fprintf(stderr, "Warning: no jurisdictions loaded from the database\n");

    while (!glfwWindowShouldClose(window))
#endif
    {
        // Poll and handle events (inputs, window resize, etc.)
        // You can read the io.WantCaptureMouse, io.WantCaptureKeyboard flags to tell if dear imgui wants to use your inputs.
        // - When io.WantCaptureMouse is true, do not dispatch mouse input data to your main application, or clear/overwrite your copy of the mouse data.
        // - When io.WantCaptureKeyboard is true, do not dispatch keyboard input data to your main application, or clear/overwrite your copy of the keyboard data.
        // Generally you may always pass all inputs to dear imgui, and hide them from your application based on those two flags.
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
        
        
        // DRAZA START------------------------------------------------------------------------------------
        //            ------------------------------------------------------------------------------------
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
            case 0: drawHoldersTab(registry, assets, book, asset, Data, countries, notifier); break;
            case 1: drawMintTab(registry, book, asset, Data);                                 break;
            case 2: drawTransferTab(registry, book, asset, coord, audit, notifier);           break;
            case 3: drawAuditTab(audit);                                                      break;
            case 4: drawReportsTab(registry, book, asset, audit);                             break;
            case 5: drawOnChainSettings(bridge, registry, asset);                             break;
            case 6: drawAssetsTab(assets, activeAsset, Data, bridge);                         break;
        }
        
        
        
        ImGui::EndChild();

        ImGui::End();
        
        
        
        
        
        

        
        
        
        
        
        
        
        
        
        
        
        //            ------------------------------------------------------------------------------------
        // End DRAZA------------------------------------------------------------------------------------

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
#ifdef __EMSCRIPTEN__
    EMSCRIPTEN_MAINLOOP_END;
#endif

    // Cleanup
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();

    glfwDestroyWindow(window);
    glfwTerminate();

    return 0;
}
