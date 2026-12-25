/*******************************************************************************************
*
*   raygui - Control capture core headless tests (phase 1 + phase 2)
*
*   Uses RAYGUI_STANDALONE with a deterministic fake input backend to verify:
*       - automatic ids and topmost hit capture
*       - press frame is capture-only, click results are delivered on release
*       - drag threshold and direction arbitration
*       - hover ownership (topmost hit, capture holder)
*       - modal interception for text boxes and dropdowns
*       - one discrete control trigger per frame
*       - host-owned GuiContext pointer injection and pointerCaptured write-back
*       - GuiCancel / GuiReleaseCapture / runtime drag threshold
*
*   LICENSE: zlib/libpng
*
**********************************************************************************************/

#include <stdio.h>
#include <string.h>

#define RAYGUI_STANDALONE

// Pointer state is injected through GuiContext; the standalone backend still supplies
// the auxiliary wheel/keyboard input used by a few controls.
#define GUI_SCROLL_DELTA        GetMouseWheelMove()
#define GUI_KEY_DOWN(key)       IsKeyDown(key)
#define GUI_KEY_PRESSED(key)    IsKeyPressed(key)
#define GUI_INPUT_KEY           GetCharPressed()

#define RAYGUI_IMPLEMENTATION
#include "raygui.h"

//----------------------------------------------------------------------------------
// Fake input state, driven by the test frame helper
//----------------------------------------------------------------------------------
static Vector2 gMouse = { 0, 0 };
static bool gMouseDown = false;
static bool gMousePressed = false;
static bool gMouseReleased = false;
static float gWheel = 0.0f;
static int gKeyPressed = 0;
static int gKeyDown = 0;
static int gCharPressed = 0;
static const char *gClipboardText = NULL;

//----------------------------------------------------------------------------------
// Fake raylib backend (standalone mode)
//----------------------------------------------------------------------------------
static Rectangle gFontRecs[256] = { 0 };
static GlyphInfo gFontGlyphs[256] = { 0 };

static Vector2 GetMousePosition(void) { return gMouse; }
static float GetMouseWheelMove(void) { return gWheel; }
static bool IsMouseButtonDown(int button) { (void)button; return gMouseDown; }
static bool IsMouseButtonPressed(int button) { (void)button; return gMousePressed; }
static bool IsMouseButtonReleased(int button) { (void)button; return gMouseReleased; }
static bool IsKeyDown(int key) { return (key == gKeyDown); }
static bool IsKeyPressed(int key) { return (key == gKeyPressed)? true : false; }
static int GetCharPressed(void) { return gCharPressed; }
static const char *GetClipboardText(void) { return gClipboardText; }

static void DrawRectangle(int x, int y, int width, int height, Color color) { (void)x; (void)y; (void)width; (void)height; (void)color; }
static void DrawRectangleRec(Rectangle rec, Color color) { (void)rec; (void)color; }
static void DrawRectangleGradientEx(Rectangle rec, Color col1, Color col2, Color col3, Color col4) { (void)rec; (void)col1; (void)col2; (void)col3; (void)col4; }

static Font GetFontDefault(void)
{
    Font font = { 0 };
    font.texture.id = 1;
    font.baseSize = 10;
    font.glyphCount = 256;
    font.glyphPadding = 0;
    font.recs = gFontRecs;
    font.glyphs = gFontGlyphs;
    return font;
}

static Font LoadFontEx(const char *fileName, int fontSize, int *codepoints, int codepointCount)
{
    (void)fileName; (void)fontSize; (void)codepoints; (void)codepointCount;
    return GetFontDefault();
}

static Texture2D LoadTextureFromImage(Image image) { (void)image; Texture2D tex = { 0 }; return tex; }
static void UnloadTexture(Texture2D texture) { (void)texture; }
static void SetShapesTexture(Texture2D tex, Rectangle rec) { (void)tex; (void)rec; }

static char *LoadFileText(const char *fileName) { (void)fileName; return NULL; }
static void UnloadFileText(char *text) { (void)text; }
static const char *GetDirectoryPath(const char *filePath) { (void)filePath; return NULL; }
static int *LoadCodepoints(const char *text, int *count) { (void)text; if (count != NULL) *count = 0; return NULL; }
static void UnloadCodepoints(int *codepoints) { (void)codepoints; }
static unsigned char *DecompressData(const unsigned char *compData, int compDataSize, int *dataSize)
{
    (void)compData; (void)compDataSize;
    if (dataSize != NULL) *dataSize = 0;
    return NULL;
}

static Vector2 MeasureTextEx(Font font, const char *text, float fontSize, float spacing)
{
    (void)font; (void)text; (void)fontSize; (void)spacing;
    Vector2 size = { 0, 0 };
    return size;
}

static int GetGlyphIndex(Font font, int codepoint) { (void)font; (void)codepoint; return 0; }
static int GetCodepoint(const char *text, int *codepointSize)
{
    if (codepointSize != NULL) *codepointSize = (text == NULL || text[0] == '\0')? 0 : 1;
    return (text == NULL || text[0] == '\0')? 0 : (int)(unsigned char)text[0];
}
static int GetCodepointPrevious(const char *text, int *codepointSize)
{
    (void)text;
    if (codepointSize != NULL) *codepointSize = 0;
    return 0;
}
static void DrawTexturePro(Texture2D texture, Rectangle source, Rectangle dest, Vector2 origin, float rotation, Color tint)
{
    (void)texture; (void)source; (void)dest; (void)origin; (void)rotation; (void)tint;
}
static void DrawTextCodepoint(Font font, int codepoint, Vector2 position, float fontSize, Color tint)
{
    (void)font; (void)codepoint; (void)position; (void)fontSize; (void)tint;
}
static int GetScreenWidth(void) { return 800; }
static int GetScreenHeight(void) { return 600; }

//----------------------------------------------------------------------------------
// Test helpers
//----------------------------------------------------------------------------------
static int gChecks = 0;
static int gFailures = 0;

#define CHECK(cond, msg) do { \
    gChecks++; \
    if (!(cond)) { gFailures++; printf("FAIL: %s (%s:%d)\n", msg, __FILE__, __LINE__); } \
} while (0)

static void ResetGui(void)
{
    memset(&guiCapture, 0, sizeof(guiCapture));
    gWheel = 0.0f;
    gKeyPressed = 0;
    gKeyDown = 0;
    gCharPressed = 0;
    gClipboardText = NULL;
    gMouse = RAYGUI_CLITERAL(Vector2){ 0, 0 };
    gMouseDown = false;
    gMousePressed = false;
    gMouseReleased = false;
}

// Start a frame on the default context with the given pointer state
static void Begin(Vector2 position, bool down, bool pressed, bool released)
{
    guiCapture.pointerPosition = position;
    guiCapture.pointerDown = down;
    guiCapture.pointerPressed = pressed;
    guiCapture.pointerReleased = released;
    GuiBegin(NULL);
}

static void End(void) { GuiEnd(); }

// Helper for tests that own their context: fill the pointer snapshot before GuiBegin
static void BeginContext(GuiContext *ctx, Vector2 position, bool down, bool pressed, bool released)
{
    ctx->pointerPosition = position;
    ctx->pointerDown = down;
    ctx->pointerPressed = pressed;
    ctx->pointerReleased = released;
    GuiBegin(ctx);
}

// Press on the given position and release on the next frame at the same place
static void PressRelease(Vector2 position, void (*draw)(void))
{
    Begin(position, true, true, false);
    draw();
    End();

    Begin(position, false, false, true);
    draw();
    End();
}

//----------------------------------------------------------------------------------
// Test controls
//----------------------------------------------------------------------------------
static int gLowerClicks = 0;
static int gUpperClicks = 0;
static void DrawOverlappingButtons(void)
{
    Rectangle lower = { 0, 0, 100, 100 };
    Rectangle upper = { 50, 0, 100, 100 };
    if (GuiButton(lower, NULL)) gLowerClicks++;
    if (GuiButton(upper, NULL)) gUpperClicks++;
}

static int gButtonClicks = 0;
static void DrawSingleButton(void)
{
    if (GuiButton(RAYGUI_CLITERAL(Rectangle){ 0, 0, 100, 100 }, NULL)) gButtonClicks++;
}

static float gSliderValue = 0.5f;
static int gSliderResult = 0;
static void DrawSliderOnly(void)
{
    gSliderResult = GuiSlider(RAYGUI_CLITERAL(Rectangle){ 0, 0, 200, 30 }, NULL, NULL, &gSliderValue, 0.0f, 1.0f);
}

static int gOverlayButtonClicks = 0;
static void DrawSliderWithButton(void)
{
    gSliderResult = GuiSlider(RAYGUI_CLITERAL(Rectangle){ 0, 0, 200, 30 }, NULL, NULL, &gSliderValue, 0.0f, 1.0f);
    if (GuiButton(RAYGUI_CLITERAL(Rectangle){ 80, 0, 60, 30 }, NULL)) gOverlayButtonClicks++;
}

static char gTextBoxText[32] = "abc";
static int gTextBoxResult = 0;
static void DrawTextBoxOnly(void)
{
    gTextBoxResult = GuiTextBox(RAYGUI_CLITERAL(Rectangle){ 0, 0, 120, 30 }, gTextBoxText, 32);
}

static int gUnderlayClicks = 0;
static void DrawTextBoxOverButton(void)
{
    // Button drawn first (bottom), text box on top
    if (GuiButton(RAYGUI_CLITERAL(Rectangle){ 0, 0, 120, 30 }, NULL)) gUnderlayClicks++;
    gTextBoxResult = GuiTextBox(RAYGUI_CLITERAL(Rectangle){ 0, 0, 120, 30 }, gTextBoxText, 32);
}

static int gValue = 10;
static int gValueResult = 0;
static void DrawValueBoxOnly(void)
{
    gValueResult = GuiValueBox(RAYGUI_CLITERAL(Rectangle){ 0, 0, 120, 30 }, NULL, &gValue, 0, 100);
}

static int gDropdownActive = 0;
static int gDropdownResult = 0;

static int gUnderDropdownClicks = 0;
static void DrawDropdownOverButton(void)
{
    if (GuiButton(RAYGUI_CLITERAL(Rectangle){ 0, 0, 200, 200 }, NULL)) gUnderDropdownClicks++;
    gDropdownResult = GuiDropdownBox(RAYGUI_CLITERAL(Rectangle){ 0, 0, 120, 30 }, "A;B;C", &gDropdownActive);
}

static int gComboActive = 0;
static int gComboResult = 0;
static void DrawComboBox(void)
{
    gComboResult = GuiComboBox(RAYGUI_CLITERAL(Rectangle){ 0, 0, 120, 30 }, "A;B;C", &gComboActive);
}

static Vector2 gScroll = { 0, 0 };
static int gScrollResult = 0;
static void DrawScrollPanel(void)
{
    Rectangle view = { 0 };
    gScrollResult = GuiScrollPanel(RAYGUI_CLITERAL(Rectangle){ 0, 0, 200, 200 }, NULL,
        RAYGUI_CLITERAL(Rectangle){ 0, 0, 600, 600 }, &gScroll, &view);
}

static int gGridResult = 0;
static Vector2 gGridCell = { -1, -1 };
static void DrawGrid(void)
{
    gGridResult = GuiGrid(RAYGUI_CLITERAL(Rectangle){ 0, 0, 200, 200 }, NULL, 20.0f, 2, &gGridCell);
}

//----------------------------------------------------------------------------------
// Tests
//----------------------------------------------------------------------------------
static void TestTopmostWins(void)
{
    ResetGui();
    gLowerClicks = 0;
    gUpperClicks = 0;

    Begin(RAYGUI_CLITERAL(Vector2){ 60, 50 }, true, true, false);
    DrawOverlappingButtons();
    End();

    CHECK(GuiGetCapturedId() == 2, "topmost control is the tentative owner on press");
    CHECK((gLowerClicks == 0) && (gUpperClicks == 0), "no control triggers on the press frame");

    Begin(RAYGUI_CLITERAL(Vector2){ 60, 50 }, false, false, true);
    DrawOverlappingButtons();
    End();

    CHECK(gUpperClicks == 1, "topmost control triggers on release");
    CHECK(gLowerClicks == 0, "covered control does not trigger");
    CHECK(GuiGetCapturedId() == 2, "captured id is visible during the release frame");

    Begin(RAYGUI_CLITERAL(Vector2){ 60, 50 }, false, false, false);
    DrawOverlappingButtons();
    End();

    CHECK(GuiGetCapturedId() == 0, "capture clears on the next idle frame");
}

static void TestEmptyPressDoesNotClick(void)
{
    ResetGui();
    gButtonClicks = 0;

    Begin(RAYGUI_CLITERAL(Vector2){ 20, 20 }, true, true, false);
    DrawSingleButton();
    End();
    CHECK(GuiGetCapturedId() == 1, "button is tentative when pressed over it");

    Begin(RAYGUI_CLITERAL(Vector2){ 300, 300 }, true, true, false);
    DrawSingleButton();
    End();

    Begin(RAYGUI_CLITERAL(Vector2){ 50, 50 }, false, false, true);
    DrawSingleButton();
    End();

    CHECK(gButtonClicks == 0, "press on empty space cannot be recovered by releasing over a button");
}

static void TestThresholdClickAndDrag(void)
{
    ResetGui();
    gButtonClicks = 0;

    // Click within the threshold
    PressRelease(RAYGUI_CLITERAL(Vector2){ 50, 50 }, DrawSingleButton);
    CHECK(gButtonClicks == 1, "click within the drag threshold triggers on release");

    // Drag beyond the threshold: no draggable ancestor, the tentative owner keeps the capture
    ResetGui();
    gButtonClicks = 0;

    Begin(RAYGUI_CLITERAL(Vector2){ 50, 50 }, true, true, false);
    DrawSingleButton();
    End();

    Begin(RAYGUI_CLITERAL(Vector2){ 80, 50 }, true, false, false);
    DrawSingleButton();
    End();
    CHECK(GuiGetCapturedId() == 1, "drag with no direction owner keeps the tentative capture");

    Begin(RAYGUI_CLITERAL(Vector2){ 80, 50 }, false, false, true);
    DrawSingleButton();
    End();
    CHECK(gButtonClicks == 1, "button still triggers when dragged beyond the threshold");
}

static void TestReleaseOutsideCancels(void)
{
    ResetGui();
    gButtonClicks = 0;

    Begin(RAYGUI_CLITERAL(Vector2){ 50, 50 }, true, true, false);
    DrawSingleButton();
    End();

    Begin(RAYGUI_CLITERAL(Vector2){ 300, 300 }, false, false, true);
    DrawSingleButton();
    End();

    CHECK(gButtonClicks == 0, "discrete control released outside its bounds is cancelled");

    // Dragging outside and releasing outside must also cancel
    ResetGui();
    gButtonClicks = 0;

    Begin(RAYGUI_CLITERAL(Vector2){ 50, 50 }, true, true, false);
    DrawSingleButton();
    End();

    Begin(RAYGUI_CLITERAL(Vector2){ 300, 300 }, true, false, false);
    DrawSingleButton();
    End();

    Begin(RAYGUI_CLITERAL(Vector2){ 300, 300 }, false, false, true);
    DrawSingleButton();
    End();

    CHECK(gButtonClicks == 0, "discrete control dragged and released outside is cancelled");
}

static void TestContinuousDragOutside(void)
{
    ResetGui();
    gSliderValue = 0.5f;
    gSliderResult = RESULT_NONE;

    Begin(RAYGUI_CLITERAL(Vector2){ 100, 15 }, true, true, false);
    DrawSliderOnly();
    End();

    // Drag past the right edge of the slider, then release outside
    Begin(RAYGUI_CLITERAL(Vector2){ 260, 15 }, true, false, false);
    DrawSliderOnly();
    End();
    CHECK(gSliderValue > 0.9f, "slider keeps dragging outside its bounds");

    Begin(RAYGUI_CLITERAL(Vector2){ 260, 15 }, false, false, true);
    DrawSliderOnly();
    End();
    CHECK(gSliderResult == RESULT_NONE, "continuous drag release outside does not repeat a result");
}

static void TestSliderThreshold(void)
{
    ResetGui();
    gSliderValue = 0.5f;
    gSliderResult = RESULT_NONE;

    Begin(RAYGUI_CLITERAL(Vector2){ 100, 15 }, true, true, false);
    DrawSliderOnly();
    End();
    CHECK(gSliderValue == 0.5f, "slider does not change value on the press frame");

    Begin(RAYGUI_CLITERAL(Vector2){ 160, 15 }, true, false, false);
    DrawSliderOnly();
    End();
    CHECK(GuiGetCapturedId() == 1, "slider captures after crossing the drag threshold");
    CHECK(gSliderValue > 0.5f, "slider updates value after the drag threshold");
    CHECK(gSliderResult == RESULT_CHANGED, "slider returns RESULT_CHANGED when value changes");

    float valueOnRelease = gSliderValue;
    gSliderResult = RESULT_NONE;
    Begin(RAYGUI_CLITERAL(Vector2){ 160, 15 }, false, false, true);
    DrawSliderOnly();
    End();
    CHECK(gSliderValue == valueOnRelease, "slider does not apply value again on release");
    CHECK(gSliderResult == RESULT_NONE, "slider does not repeat a result on release");
}

static void TestSliderQuickClick(void)
{
    ResetGui();
    gSliderValue = 0.5f;
    gSliderResult = RESULT_NONE;

    PressRelease(RAYGUI_CLITERAL(Vector2){ 170, 15 }, DrawSliderOnly);

    CHECK(gSliderValue > 0.7f, "quick click applies slider position on release");
    CHECK(gSliderResult == RESULT_CHANGED, "quick click returns RESULT_CHANGED");
}

static void TestDirectionArbitration(void)
{
    ResetGui();
    gSliderValue = 0.5f;
    gSliderResult = RESULT_NONE;
    gOverlayButtonClicks = 0;

    Begin(RAYGUI_CLITERAL(Vector2){ 100, 15 }, true, true, false);
    DrawSliderWithButton();
    End();
    CHECK(GuiGetCapturedId() == 2, "overlay button is tentative on press");

    Begin(RAYGUI_CLITERAL(Vector2){ 160, 15 }, true, false, false);
    DrawSliderWithButton();
    End();
    CHECK(GuiGetCapturedId() == 1, "horizontal drag transfers capture to the slider under the button");
    CHECK(gOverlayButtonClicks == 0, "overlay button does not trigger when arbitration transfers capture");

    Begin(RAYGUI_CLITERAL(Vector2){ 160, 15 }, false, false, true);
    DrawSliderWithButton();
    End();
    CHECK(gOverlayButtonClicks == 0, "overlay button stays cancelled after release");
}

static void TestHoverOwnership(void)
{
    ResetGui();
    gLowerClicks = 0;
    gUpperClicks = 0;

    // First idle frame builds the hit stack, hover is resolved at frame end
    Begin(RAYGUI_CLITERAL(Vector2){ 60, 50 }, false, false, false);
    DrawOverlappingButtons();
    End();

    Begin(RAYGUI_CLITERAL(Vector2){ 60, 50 }, false, false, false);
    DrawOverlappingButtons();
    End();
    CHECK(guiCapture.hoverId == 2, "hover only targets the topmost hit control");

    Begin(RAYGUI_CLITERAL(Vector2){ 300, 300 }, false, false, false);
    DrawOverlappingButtons();
    End();
    CHECK(guiCapture.hoverIdNext == 0, "hover clears when the pointer leaves every control");
}

static void TestTextBoxCommit(void)
{
    ResetGui();
    strcpy(gTextBoxText, "abc");
    gTextBoxResult = RESULT_NONE;

    // Press inside starts editing
    Begin(RAYGUI_CLITERAL(Vector2){ 10, 10 }, true, true, false);
    DrawTextBoxOnly();
    End();
    CHECK(GuiIsEditing(), "press inside enters text edit mode");
    CHECK(gTextBoxResult == RESULT_NONE, "entering edit mode does not return a result");

    // Release inside keeps editing, no result
    Begin(RAYGUI_CLITERAL(Vector2){ 10, 10 }, false, false, true);
    DrawTextBoxOnly();
    End();
    CHECK(GuiIsEditing(), "release inside keeps edit mode");
    CHECK(gTextBoxResult == RESULT_NONE, "focus click does not return a commit");

    // ENTER commits immediately
    gKeyPressed = KEY_ENTER;
    Begin(RAYGUI_CLITERAL(Vector2){ 10, 10 }, false, false, false);
    DrawTextBoxOnly();
    End();
    gKeyPressed = 0;
    CHECK(!GuiIsEditing(), "ENTER exits text edit mode");
    CHECK(gTextBoxResult == RESULT_PRESSED, "ENTER delivers the commit result");
    CHECK(strcmp(gTextBoxText, "abc") == 0, "text buffer is preserved by the GUI");
}

static void TestTextBoxOutsideCommit(void)
{
    ResetGui();
    strcpy(gTextBoxText, "abc");
    gTextBoxResult = RESULT_NONE;
    gUnderlayClicks = 0;

    // Enter edit mode
    Begin(RAYGUI_CLITERAL(Vector2){ 10, 10 }, true, true, false);
    DrawTextBoxOverButton();
    End();
    Begin(RAYGUI_CLITERAL(Vector2){ 10, 10 }, false, false, true);
    DrawTextBoxOverButton();
    End();
    CHECK(GuiIsEditing(), "text box is editing before the outside click");

    // Outside press exits edit mode; the underlying button must not react
    Begin(RAYGUI_CLITERAL(Vector2){ 300, 300 }, true, true, false);
    DrawTextBoxOverButton();
    End();
    CHECK(!GuiIsEditing(), "outside press exits edit mode immediately");
    CHECK(gUnderlayClicks == 0, "underlying button does not react on the outside press frame");

    // Release delivers the commit and still must not trigger the button
    gTextBoxResult = RESULT_NONE;
    Begin(RAYGUI_CLITERAL(Vector2){ 300, 300 }, false, false, true);
    DrawTextBoxOverButton();
    End();
    CHECK(gTextBoxResult == RESULT_PRESSED, "outside click delivers the commit on release");
    CHECK(gUnderlayClicks == 0, "underlying button does not react on the outside release frame");
}

static void TestValueBox(void)
{
    ResetGui();
    gValue = 10;
    gValueResult = RESULT_NONE;

    Begin(RAYGUI_CLITERAL(Vector2){ 10, 10 }, true, true, false);
    DrawValueBoxOnly();
    End();
    CHECK(GuiIsEditing(), "value box press enters edit mode");

    gKeyPressed = KEY_ENTER;
    Begin(RAYGUI_CLITERAL(Vector2){ 10, 10 }, false, false, false);
    DrawValueBoxOnly();
    End();
    gKeyPressed = 0;
    CHECK(!GuiIsEditing(), "value box ENTER exits edit mode");
    CHECK(gValueResult == RESULT_PRESSED, "value box ENTER delivers a commit result");
}

static void TestValueBoxParseOnCommit(void)
{
    ResetGui();
    gValue = 10;
    gValueResult = RESULT_NONE;

    // Enter edit mode
    PressRelease(RAYGUI_CLITERAL(Vector2){ 10, 10 }, DrawValueBoxOnly);
    CHECK(GuiIsEditing(), "value box is editing");

    // Typing changes only the text, not the value
    gCharPressed = '5';
    Begin(RAYGUI_CLITERAL(Vector2){ 10, 10 }, false, false, false);
    DrawValueBoxOnly();
    End();
    gCharPressed = 0;
    CHECK(gValue == 10, "value is not parsed while typing");

    // ENTER commits and parses, clamping to the configured maximum
    gKeyPressed = KEY_ENTER;
    Begin(RAYGUI_CLITERAL(Vector2){ 10, 10 }, false, false, false);
    DrawValueBoxOnly();
    End();
    gKeyPressed = 0;

    CHECK(gValue == 100, "value is parsed and clamped on commit");
    CHECK(gValueResult == RESULT_PRESSED, "commit result is returned after parsing");

    // Invalid text keeps the previous value
    ResetGui();
    gValue = 10;
    gValueResult = RESULT_NONE;
    PressRelease(RAYGUI_CLITERAL(Vector2){ 10, 10 }, DrawValueBoxOnly);

    gKeyPressed = KEY_BACKSPACE;
    Begin(RAYGUI_CLITERAL(Vector2){ 10, 10 }, false, false, false);
    DrawValueBoxOnly();
    End();
    Begin(RAYGUI_CLITERAL(Vector2){ 10, 10 }, false, false, false);
    DrawValueBoxOnly();
    End();
    gKeyPressed = 0;

    gCharPressed = 'x';
    Begin(RAYGUI_CLITERAL(Vector2){ 10, 10 }, false, false, false);
    DrawValueBoxOnly();
    End();
    gCharPressed = 0;

    gKeyPressed = KEY_ENTER;
    Begin(RAYGUI_CLITERAL(Vector2){ 10, 10 }, false, false, false);
    DrawValueBoxOnly();
    End();
    gKeyPressed = 0;

    CHECK(gValue == 10, "invalid text keeps the previous value on commit");
}

static float gFloatValue = 1.5f;
static int gFloatResult = RESULT_NONE;

static void DrawFloatValueBoxOnly(void)
{
    gFloatResult = GuiValueBoxFloat(RAYGUI_CLITERAL(Rectangle){ 0, 0, 120, 30 }, NULL, &gFloatValue, 0.0f, 0.0f);
}

static void DrawFloatValueBoxRange(void)
{
    gFloatResult = GuiValueBoxFloat(RAYGUI_CLITERAL(Rectangle){ 0, 0, 120, 30 }, NULL, &gFloatValue, 0.0f, 2.0f);
}

static void TestValueBoxFloat(void)
{
    ResetGui();
    gFloatValue = 1.5f;
    gFloatResult = RESULT_NONE;

    PressRelease(RAYGUI_CLITERAL(Vector2){ 110, 10 }, DrawFloatValueBoxOnly);
    CHECK(GuiIsEditing(), "float value box enters edit mode");

    gCharPressed = '2';
    Begin(RAYGUI_CLITERAL(Vector2){ 110, 10 }, false, false, false);
    DrawFloatValueBoxOnly();
    End();
    gCharPressed = 0;

    CHECK(gFloatValue == 1.5f, "float value is not parsed while typing");

    gKeyPressed = KEY_ENTER;
    Begin(RAYGUI_CLITERAL(Vector2){ 110, 10 }, false, false, false);
    DrawFloatValueBoxOnly();
    End();
    gKeyPressed = 0;

    CHECK(gFloatValue == 1.52f, "float value is parsed on commit");
    CHECK(gFloatResult == RESULT_PRESSED, "float value box returns the commit result");

    // Invalid text keeps the previous value
    PressRelease(RAYGUI_CLITERAL(Vector2){ 110, 10 }, DrawFloatValueBoxOnly);

    for (int i = 0; i < 4; i++)
    {
        gKeyPressed = KEY_BACKSPACE;
        Begin(RAYGUI_CLITERAL(Vector2){ 110, 10 }, false, false, false);
        DrawFloatValueBoxOnly();
        End();
    }
    gKeyPressed = 0;

    gCharPressed = 'x';
    Begin(RAYGUI_CLITERAL(Vector2){ 110, 10 }, false, false, false);
    DrawFloatValueBoxOnly();
    End();
    gCharPressed = 0;

    gKeyPressed = KEY_ENTER;
    Begin(RAYGUI_CLITERAL(Vector2){ 110, 10 }, false, false, false);
    DrawFloatValueBoxOnly();
    End();
    gKeyPressed = 0;

    CHECK(gFloatValue == 1.52f, "invalid float text keeps the previous value");
}

static int gUnboundedValue = 500;

static void DrawUnboundedValueBox(void)
{
    gValueResult = GuiValueBox(RAYGUI_CLITERAL(Rectangle){ 0, 0, 120, 30 }, NULL, &gUnboundedValue, 0, 0);
}

static void TestValueBoxLimits(void)
{
    ResetGui();
    gFloatValue = 5.0f;

    // maxValue > minValue: external values and commits are clamped
    Begin(RAYGUI_CLITERAL(Vector2){ 110, 10 }, false, false, false);
    DrawFloatValueBoxRange();
    End();
    CHECK(gFloatValue == 2.0f, "float value box clamps external values when a range is set");

    gFloatValue = 1.0f;
    PressRelease(RAYGUI_CLITERAL(Vector2){ 110, 10 }, DrawFloatValueBoxRange);

    gCharPressed = '5';
    Begin(RAYGUI_CLITERAL(Vector2){ 110, 10 }, false, false, false);
    DrawFloatValueBoxRange();
    End();
    gCharPressed = 0;

    gKeyPressed = KEY_ENTER;
    Begin(RAYGUI_CLITERAL(Vector2){ 110, 10 }, false, false, false);
    DrawFloatValueBoxRange();
    End();
    gKeyPressed = 0;

    CHECK(gFloatValue == 2.0f, "float value box clamps on commit");

    // maxValue <= minValue: no range limit for int ValueBox
    ResetGui();
    gUnboundedValue = 500;
    Begin(RAYGUI_CLITERAL(Vector2){ 110, 10 }, false, false, false);
    DrawUnboundedValueBox();
    End();
    CHECK(gUnboundedValue == 500, "value box keeps out-of-range values when maxValue <= minValue");

    PressRelease(RAYGUI_CLITERAL(Vector2){ 110, 10 }, DrawUnboundedValueBox);
    gCharPressed = '1';
    Begin(RAYGUI_CLITERAL(Vector2){ 110, 10 }, false, false, false);
    DrawUnboundedValueBox();
    End();
    gCharPressed = 0;

    gKeyPressed = KEY_ENTER;
    Begin(RAYGUI_CLITERAL(Vector2){ 110, 10 }, false, false, false);
    DrawUnboundedValueBox();
    End();
    gKeyPressed = 0;

    CHECK(gUnboundedValue == 5001, "value box does not clamp on commit when maxValue <= minValue");
}

static int gPendingA = 10;
static int gPendingB = 20;

static void DrawReverseValueBoxes(void)
{
    // B is drawn first on purpose: A switches focus to B before A processes its own commit
    GuiValueBox(RAYGUI_CLITERAL(Rectangle){ 0, 40, 120, 30 }, NULL, &gPendingB, 0, 100);
    GuiValueBox(RAYGUI_CLITERAL(Rectangle){ 0, 0, 120, 30 }, NULL, &gPendingA, 0, 100);
}

static void TestValueBoxFocusSwitchKeepsPendingText(void)
{
    ResetGui();
    gPendingA = 10;
    gPendingB = 20;

    PressRelease(RAYGUI_CLITERAL(Vector2){ 110, 10 }, DrawReverseValueBoxes);
    CHECK(GuiIsEditing(), "first value box is editing");

    gCharPressed = '7';
    Begin(RAYGUI_CLITERAL(Vector2){ 110, 10 }, false, false, false);
    DrawReverseValueBoxes();
    End();
    gCharPressed = 0;

    // First click on B only commits A
    PressRelease(RAYGUI_CLITERAL(Vector2){ 110, 50 }, DrawReverseValueBoxes);
    CHECK(!GuiIsEditing(), "first click on another value box only commits");
    CHECK(gPendingA == 100, "focus switch still commits the old value box text");

    // Second click enters B
    PressRelease(RAYGUI_CLITERAL(Vector2){ 110, 50 }, DrawReverseValueBoxes);
    CHECK(GuiIsEditing(), "second value box takes focus on the second click");

    gCharPressed = '9';
    Begin(RAYGUI_CLITERAL(Vector2){ 110, 50 }, false, false, false);
    DrawReverseValueBoxes();
    End();
    gCharPressed = 0;

    gKeyPressed = KEY_ENTER;
    Begin(RAYGUI_CLITERAL(Vector2){ 110, 50 }, false, false, false);
    DrawReverseValueBoxes();
    End();
    gKeyPressed = 0;

    CHECK(gPendingB == 100, "new value box edits and commits its own text");
}

static int gChainA = 10;
static int gChainB = 20;
static int gChainC = 30;

static void DrawChainedValueBoxes(void)
{
    GuiValueBox(RAYGUI_CLITERAL(Rectangle){ 0, 80, 120, 30 }, NULL, &gChainC, 0, 999);
    GuiValueBox(RAYGUI_CLITERAL(Rectangle){ 0, 40, 120, 30 }, NULL, &gChainB, 0, 999);
    GuiValueBox(RAYGUI_CLITERAL(Rectangle){ 0, 0, 120, 30 }, NULL, &gChainA, 0, 999);
}

static void TestValueBoxChainedFocus(void)
{
    ResetGui();
    gChainA = 10;
    gChainB = 20;
    gChainC = 30;

    // A: 10 -> "107"
    PressRelease(RAYGUI_CLITERAL(Vector2){ 110, 10 }, DrawChainedValueBoxes);
    gCharPressed = '7';
    Begin(RAYGUI_CLITERAL(Vector2){ 110, 10 }, false, false, false);
    DrawChainedValueBoxes();
    End();
    gCharPressed = 0;

    // B drawn before A: first click commits A
    PressRelease(RAYGUI_CLITERAL(Vector2){ 110, 50 }, DrawChainedValueBoxes);
    // Second click starts editing B
    PressRelease(RAYGUI_CLITERAL(Vector2){ 110, 50 }, DrawChainedValueBoxes);
    gCharPressed = '9';
    Begin(RAYGUI_CLITERAL(Vector2){ 110, 50 }, false, false, false);
    DrawChainedValueBoxes();
    End();
    gCharPressed = 0;

    // First click on C commits B; B must preserve its own text
    PressRelease(RAYGUI_CLITERAL(Vector2){ 110, 90 }, DrawChainedValueBoxes);

    CHECK(gChainA == 107, "first value box commits its own text");
    CHECK(gChainB == 209, "second value box preserves its text across another focus switch");
    CHECK(gChainC == 30, "third value box starts with its own value");
}

static int gOverlapTextResult = RESULT_NONE;
static void DrawDropdownOverTextBox(void)
{
    GuiDropdownBox(RAYGUI_CLITERAL(Rectangle){ 0, 0, 120, 30 }, "A;B;C", &gDropdownActive);
    gOverlapTextResult = GuiTextBox(RAYGUI_CLITERAL(Rectangle){ 0, 40, 120, 30 }, gTextBoxText, 32);
}

static void TestDropdownBlocksTextBoxUnderneath(void)
{
    ResetGui();
    gDropdownActive = 0;
    gOverlapTextResult = RESULT_NONE;
    strcpy(gTextBoxText, "abc");

    // Open the dropdown
    PressRelease(RAYGUI_CLITERAL(Vector2){ 10, 10 }, DrawDropdownOverTextBox);

    // Click an item: the TextBox underneath must not steal the edit focus
    PressRelease(RAYGUI_CLITERAL(Vector2){ 10, 50 }, DrawDropdownOverTextBox);

    CHECK(!GuiIsEditing(), "open dropdown does not start the text box underneath");
    CHECK(strcmp(gTextBoxText, "abc") == 0, "text box underneath keeps its text");
    CHECK(gOverlapTextResult == RESULT_NONE, "text box underneath receives no commit");
}

static void TestDropdownModal(void)
{
    ResetGui();
    gDropdownActive = 0;
    gDropdownResult = RESULT_NONE;
    gUnderDropdownClicks = 0;

    // Open on release
    PressRelease(RAYGUI_CLITERAL(Vector2){ 50, 15 }, DrawDropdownOverButton);
    CHECK((guiCapture.editId != 0), "dropdown opens on release");
    CHECK(gDropdownResult == RESULT_PRESSED, "dropdown open returns RESULT_PRESSED");

    // Select the second item
    int spacing = GuiGetStyle(DROPDOWNBOX, DROPDOWN_ITEMS_SPACING);
    float itemY = 0.0f + (1 + 1)*(30.0f + spacing) + 15.0f;
    PressRelease(RAYGUI_CLITERAL(Vector2){ 50, itemY }, DrawDropdownOverButton);
    CHECK(gDropdownActive == 1, "dropdown selects the item under the pointer");
    CHECK((guiCapture.editId == 0), "dropdown closes after selection");
    CHECK(gDropdownResult == RESULT_CHANGED, "dropdown selection returns RESULT_CHANGED");
    CHECK(gUnderDropdownClicks == 0, "underlying button is not triggered by the dropdown");

    // Outside click closes the dropdown without activating the button underneath
    PressRelease(RAYGUI_CLITERAL(Vector2){ 50, 15 }, DrawDropdownOverButton);
    CHECK((guiCapture.editId != 0), "dropdown reopens");

    PressRelease(RAYGUI_CLITERAL(Vector2){ 300, 300 }, DrawDropdownOverButton);
    CHECK((guiCapture.editId == 0), "outside click closes the dropdown");
    CHECK(gUnderDropdownClicks == 0, "outside click does not activate the underlying button");
}

static void TestDropdownLockedModal(void)
{
    ResetGui();
    gDropdownActive = 0;
    gUnderDropdownClicks = 0;

    // Open normally, then lock the UI: the open popup must freeze as well
    PressRelease(RAYGUI_CLITERAL(Vector2){ 50, 15 }, DrawDropdownOverButton);
    CHECK((guiCapture.editId != 0), "dropdown is open before locking");

    GuiLock();
    PressRelease(RAYGUI_CLITERAL(Vector2){ 300, 300 }, DrawDropdownOverButton);
    CHECK((guiCapture.editId != 0), "locked dropdown stays open and ignores clicks");
    CHECK(gUnderDropdownClicks == 0, "locked dropdown does not activate the underlying button");
    GuiUnlock();

    // After unlocking the normal outside click closes it
    PressRelease(RAYGUI_CLITERAL(Vector2){ 300, 300 }, DrawDropdownOverButton);
    CHECK((guiCapture.editId == 0), "dropdown closes after unlocking");
    CHECK(gUnderDropdownClicks == 0, "unlocked dropdown does not activate the underlying button");
}

static void TestLockBlocksContinuousAndTextControls(void)
{
    ResetGui();
    gSliderValue = 0.5f;
    gSliderResult = RESULT_NONE;

    // Locked slider cannot be dragged
    GuiLock();
    Begin(RAYGUI_CLITERAL(Vector2){ 100, 15 }, true, true, false);
    DrawSliderOnly();
    End();
    Begin(RAYGUI_CLITERAL(Vector2){ 170, 15 }, true, false, false);
    DrawSliderOnly();
    End();
    Begin(RAYGUI_CLITERAL(Vector2){ 170, 15 }, false, false, true);
    DrawSliderOnly();
    End();
    GuiUnlock();

    CHECK(gSliderValue == 0.5f, "locked slider does not react to dragging");
    CHECK(gSliderResult == RESULT_NONE, "locked slider returns no result");

    // Locked text box cannot enter edit mode
    ResetGui();
    strcpy(gTextBoxText, "abc");
    GuiLock();
    PressRelease(RAYGUI_CLITERAL(Vector2){ 10, 10 }, DrawTextBoxOnly);
    GuiUnlock();

    CHECK(!GuiIsEditing(), "locked text box does not enter edit mode");

    // Unlocked, the same click works
    PressRelease(RAYGUI_CLITERAL(Vector2){ 10, 10 }, DrawTextBoxOnly);
    CHECK(GuiIsEditing(), "text box edits normally after unlocking");
}

static void TestComboBoxSelector(void)
{
    ResetGui();
    gComboActive = 0;
    gComboResult = RESULT_NONE;

    int bw = GuiGetStyle(COMBOBOX, COMBO_BUTTON_WIDTH);
    int sp = GuiGetStyle(COMBOBOX, COMBO_BUTTON_SPACING);
    float selectorX = 0.0f + (120.0f - bw - sp) + sp + bw/2.0f;

    PressRelease(RAYGUI_CLITERAL(Vector2){ selectorX, 15 }, DrawComboBox);

    CHECK(gComboActive == 1, "clicking the combo selector still cycles the value");
    CHECK(gComboResult == RESULT_CHANGED, "combo selector returns RESULT_CHANGED");
}

static void TestScrollPanelWheel(void)
{
    ResetGui();
    gScroll = RAYGUI_CLITERAL(Vector2){ 0, 0 };
    gScrollResult = RESULT_NONE;

    Begin(RAYGUI_CLITERAL(Vector2){ 50, 100 }, false, false, false);
    gWheel = -1.0f;
    DrawScrollPanel();
    End();
    gWheel = 0.0f;

    CHECK(gScroll.y < 0.0f, "mouse wheel scrolls the panel");
    CHECK(gScrollResult == RESULT_CHANGED, "scroll panel returns RESULT_CHANGED when scroll changes");

    // Locked panel does not scroll
    gScroll = RAYGUI_CLITERAL(Vector2){ 0, 0 };
    GuiLock();
    Begin(RAYGUI_CLITERAL(Vector2){ 50, 100 }, false, false, false);
    gWheel = -1.0f;
    DrawScrollPanel();
    End();
    gWheel = 0.0f;
    GuiUnlock();

    CHECK(gScroll.y == 0.0f, "locked scroll panel does not scroll with the wheel");
}

static void TestScrollPanelContentDrag(void)
{
    ResetGui();
    gScroll = RAYGUI_CLITERAL(Vector2){ 0, 0 };
    gScrollResult = RESULT_NONE;

    // Press on empty content (not on a scrollbar)
    Begin(RAYGUI_CLITERAL(Vector2){ 50, 100 }, true, true, false);
    DrawScrollPanel();
    End();

    // Drag content up-left: this scrolls down-right
    Begin(RAYGUI_CLITERAL(Vector2){ 30, 70 }, true, false, false);
    DrawScrollPanel();
    End();

    CHECK(gScroll.x < 0.0f, "dragging content pans the scroll panel horizontally");
    CHECK(gScroll.y < 0.0f, "dragging content pans the scroll panel vertically");
    CHECK(gScrollResult == RESULT_CHANGED, "content drag reports RESULT_CHANGED");

    Begin(RAYGUI_CLITERAL(Vector2){ 30, 70 }, false, false, true);
    DrawScrollPanel();
    End();

    CHECK(gScroll.x < 0.0f, "scroll value is kept after releasing a content drag");

    // Locked panel must not pan either
    gScroll = RAYGUI_CLITERAL(Vector2){ 0, 0 };
    GuiLock();
    Begin(RAYGUI_CLITERAL(Vector2){ 50, 100 }, true, true, false);
    DrawScrollPanel();
    End();
    Begin(RAYGUI_CLITERAL(Vector2){ 30, 70 }, true, false, false);
    DrawScrollPanel();
    End();
    Begin(RAYGUI_CLITERAL(Vector2){ 30, 70 }, false, false, true);
    DrawScrollPanel();
    End();
    GuiUnlock();

    CHECK((gScroll.x == 0.0f) && (gScroll.y == 0.0f), "locked scroll panel does not pan by content drag");
}

static void TestScrollPanelSlowContentDrag(void)
{
    ResetGui();
    gScroll = RAYGUI_CLITERAL(Vector2){ 0, 0 };

    Begin(RAYGUI_CLITERAL(Vector2){ 50, 100 }, true, true, false);
    DrawScrollPanel();
    End();

    // Below the 5 px threshold: no pan yet
    Begin(RAYGUI_CLITERAL(Vector2){ 47, 97 }, true, false, false);
    DrawScrollPanel();
    End();
    CHECK((gScroll.x == 0.0f) && (gScroll.y == 0.0f), "content drag does not pan before the threshold");

    // Crossing the threshold must include the pre-threshold movement (total -7,-7)
    Begin(RAYGUI_CLITERAL(Vector2){ 43, 93 }, true, false, false);
    DrawScrollPanel();
    End();
    CHECK((gScroll.x == -7.0f) && (gScroll.y == -7.0f), "first active drag applies the whole gesture delta");

    Begin(RAYGUI_CLITERAL(Vector2){ 43, 93 }, false, false, true);
    DrawScrollPanel();
    End();
}

static void TestGridDoesNotTrigger(void)
{
    ResetGui();
    gGridResult = RESULT_PRESSED;
    gGridCell = RAYGUI_CLITERAL(Vector2){ -1, -1 };

    Begin(RAYGUI_CLITERAL(Vector2){ 50, 50 }, false, false, false);
    DrawGrid();
    End();

    CHECK(gGridResult == RESULT_NONE, "grid never reports a discrete result");
    CHECK(gGridCell.x == 2, "grid still reports the hovered cell");
}

static void TestModalDragKeepsCapture(void)
{
    ResetGui();
    strcpy(gTextBoxText, "abc");
    gTextBoxResult = RESULT_NONE;
    gUnderlayClicks = 0;

    // Enter edit mode
    Begin(RAYGUI_CLITERAL(Vector2){ 10, 10 }, true, true, false);
    DrawTextBoxOverButton();
    End();
    Begin(RAYGUI_CLITERAL(Vector2){ 10, 10 }, false, false, true);
    DrawTextBoxOverButton();
    End();

    // Outside press followed by a drag must keep the modal capture (no direction arbitration)
    Begin(RAYGUI_CLITERAL(Vector2){ 300, 300 }, true, true, false);
    DrawTextBoxOverButton();
    End();

    Begin(RAYGUI_CLITERAL(Vector2){ 360, 300 }, true, false, false);
    DrawTextBoxOverButton();
    End();
    CHECK(GuiGetCapturedId() == 2, "modal keeps the capture after dragging outside");

    gTextBoxResult = RESULT_NONE;
    Begin(RAYGUI_CLITERAL(Vector2){ 360, 300 }, false, false, true);
    DrawTextBoxOverButton();
    End();
    CHECK(gTextBoxResult == RESULT_PRESSED, "modal drag still delivers the commit on release");
    CHECK(gUnderlayClicks == 0, "modal drag never activates the underlying button");
}

static char gTextBoxTextA[32] = "A";
static char gTextBoxTextB[32] = "B";
static int gTextBoxResultA = RESULT_NONE;
static int gTextBoxResultB = RESULT_NONE;

static void DrawTwoTextBoxes(void)
{
    gTextBoxResultA = GuiTextBox(RAYGUI_CLITERAL(Rectangle){ 0, 0, 120, 30 }, gTextBoxTextA, 32);
    gTextBoxResultB = GuiTextBox(RAYGUI_CLITERAL(Rectangle){ 0, 40, 120, 30 }, gTextBoxTextB, 32);
}

static void TestTextBoxExclusiveInput(void)
{
    ResetGui();
    strcpy(gTextBoxTextA, "A");
    strcpy(gTextBoxTextB, "B");
    gTextBoxResultA = RESULT_NONE;
    gTextBoxResultB = RESULT_NONE;

    // Select the first text box
    PressRelease(RAYGUI_CLITERAL(Vector2){ 10, 10 }, DrawTwoTextBoxes);
    CHECK(GuiIsEditing(), "clicking a text box starts editing");

    // Typed characters go only to the selected text box
    gCharPressed = 'x';
    Begin(RAYGUI_CLITERAL(Vector2){ 300, 300 }, false, false, false);
    DrawTwoTextBoxes();
    End();
    gCharPressed = 0;

    CHECK(strcmp(gTextBoxTextA, "Ax") == 0, "selected text box receives keyboard input");
    CHECK(strcmp(gTextBoxTextB, "B") == 0, "unselected text box does not receive keyboard input");

    // First click on the second text box only commits the first one
    gTextBoxResultA = RESULT_NONE;
    PressRelease(RAYGUI_CLITERAL(Vector2){ 10, 50 }, DrawTwoTextBoxes);

    CHECK(!GuiIsEditing(), "first click on another text box only commits");
    CHECK(gTextBoxResultA == RESULT_PRESSED, "previous editor delivers its commit result");

    // Second click enters the second text box
    PressRelease(RAYGUI_CLITERAL(Vector2){ 10, 50 }, DrawTwoTextBoxes);
    CHECK(GuiIsEditing(), "second click starts editing the new text box");

    gCharPressed = 'y';
    Begin(RAYGUI_CLITERAL(Vector2){ 300, 300 }, false, false, false);
    DrawTwoTextBoxes();
    End();
    gCharPressed = 0;

    CHECK(strcmp(gTextBoxTextA, "Ax") == 0, "previous editor no longer receives keyboard input");
    CHECK(strcmp(gTextBoxTextB, "By") == 0, "new editor receives keyboard input");
}

static int gSpinnerValue = 10;
static int gSpinnerResult = RESULT_NONE;

static void DrawSpinnerOnly(void)
{
    gSpinnerResult = GuiSpinner(RAYGUI_CLITERAL(Rectangle){ 0, 0, 120, 30 }, NULL, &gSpinnerValue, 0, 100);
}

static void TestSpinnerValueBox(void)
{
    ResetGui();
    gSpinnerValue = 10;
    gSpinnerResult = RESULT_NONE;

    int buttonWidth = GuiGetStyle(VALUEBOX, SPINNER_BUTTON_WIDTH);
    Vector2 middle = { 60, 15 };
    Vector2 rightArrow = { 120.0f - buttonWidth/2.0f, 15 };

    // Middle area enters edit mode through the internal value box
    PressRelease(middle, DrawSpinnerOnly);
    CHECK(GuiIsEditing(), "spinner middle area enters edit mode via its internal value box");

    // ENTER commits the internal value box
    gKeyPressed = KEY_ENTER;
    Begin(middle, false, false, false);
    DrawSpinnerOnly();
    End();
    gKeyPressed = 0;
    CHECK(!GuiIsEditing(), "spinner ENTER exits edit mode");
    CHECK(gSpinnerResult == RESULT_PRESSED, "spinner ENTER delivers the commit result");

    // Arrow click steps the value when not editing
    int before = gSpinnerValue;
    PressRelease(rightArrow, DrawSpinnerOnly);
    CHECK(gSpinnerValue == before + 1, "spinner arrow steps the value when not editing");

    // Arrow steps are clamped to the configured range
    gSpinnerValue = 100;
    PressRelease(rightArrow, DrawSpinnerOnly);
    CHECK(gSpinnerValue == 100, "spinner arrow is clamped to the maximum value");
}

static void TestSpinnerArrowWhileEditing(void)
{
    ResetGui();
    gSpinnerValue = 10;
    gSpinnerResult = RESULT_NONE;

    int buttonWidth = GuiGetStyle(VALUEBOX, SPINNER_BUTTON_WIDTH);
    Vector2 middle = { 60, 15 };
    Vector2 rightArrow = { 120.0f - buttonWidth/2.0f, 15 };

    // Enter edit mode, then click the arrow while editing
    PressRelease(middle, DrawSpinnerOnly);
    CHECK(GuiIsEditing(), "spinner is editing before the arrow click");

    int before = gSpinnerValue;
    PressRelease(rightArrow, DrawSpinnerOnly);

    // The arrow is a separate control: the modal value box only commits on this click
    CHECK(!GuiIsEditing(), "arrow click while editing commits the spinner");
    CHECK(gSpinnerValue == before, "the first arrow click only commits, it does not step");
    CHECK(gSpinnerResult == RESULT_PRESSED, "arrow click while editing returns the commit result");

    // The next arrow click works normally
    before = gSpinnerValue;
    PressRelease(rightArrow, DrawSpinnerOnly);
    CHECK(gSpinnerValue == before + 1, "spinner arrow steps after the commit");
}

static void DrawTextBoxAndSpinner(void)
{
    gTextBoxResultA = GuiTextBox(RAYGUI_CLITERAL(Rectangle){ 0, 0, 120, 30 }, gTextBoxTextA, 32);
    gSpinnerResult = GuiSpinner(RAYGUI_CLITERAL(Rectangle){ 0, 40, 120, 30 }, NULL, &gSpinnerValue, 0, 100);
}

static void TestSpinnerTakesFocusFromTextBox(void)
{
    ResetGui();
    gTextBoxTextA[0] = '\0';
    gTextBoxResultA = RESULT_NONE;
    gSpinnerValue = 10;

    // Focus the text box first
    PressRelease(RAYGUI_CLITERAL(Vector2){ 10, 10 }, DrawTextBoxAndSpinner);
    CHECK(GuiIsEditing(), "text box is editing before clicking the spinner");

    // First click on the spinner only commits the text box
    PressRelease(RAYGUI_CLITERAL(Vector2){ 60, 55 }, DrawTextBoxAndSpinner);
    CHECK(gTextBoxResultA == RESULT_PRESSED, "previous text editor delivers its commit");
    CHECK(!GuiIsEditing(), "first click on the spinner only commits the text box");

    // Second click starts editing the spinner
    PressRelease(RAYGUI_CLITERAL(Vector2){ 60, 55 }, DrawTextBoxAndSpinner);
    CHECK(GuiIsEditing(), "second click focuses the spinner value box");

    // Keyboard input now goes to the spinner, not to the committed text box
    int spinnerValue = gSpinnerValue;
    int textLength = (int)strlen(gTextBoxTextA);

    gCharPressed = '7';
    Begin(RAYGUI_CLITERAL(Vector2){ 300, 300 }, false, false, false);
    DrawTextBoxAndSpinner();
    End();
    gCharPressed = 0;

    // ValueBox parses only on commit
    gKeyPressed = KEY_ENTER;
    Begin(RAYGUI_CLITERAL(Vector2){ 300, 300 }, false, false, false);
    DrawTextBoxAndSpinner();
    End();
    gKeyPressed = 0;

    CHECK((int)strlen(gTextBoxTextA) == textLength, "committed text box no longer receives input");
    CHECK(gSpinnerValue != spinnerValue, "spinner receives the keyboard input");
}

static int gSpinnerValueA = 10;
static int gSpinnerValueB = 20;

static void DrawTwoSpinners(void)
{
    GuiSpinner(RAYGUI_CLITERAL(Rectangle){ 0, 0, 120, 30 }, NULL, &gSpinnerValueA, 0, 100);
    GuiSpinner(RAYGUI_CLITERAL(Rectangle){ 0, 40, 120, 30 }, NULL, &gSpinnerValueB, 0, 100);
}

static void TestTwoSpinnersExclusiveInput(void)
{
    ResetGui();
    gSpinnerValueA = 10;
    gSpinnerValueB = 20;

    // Select the first spinner
    PressRelease(RAYGUI_CLITERAL(Vector2){ 60, 15 }, DrawTwoSpinners);
    CHECK(GuiIsEditing(), "clicking a spinner starts editing");

    gCharPressed = '5';
    Begin(RAYGUI_CLITERAL(Vector2){ 300, 300 }, false, false, false);
    DrawTwoSpinners();
    End();
    gCharPressed = 0;

    // ValueBox parses only on commit
    gKeyPressed = KEY_ENTER;
    Begin(RAYGUI_CLITERAL(Vector2){ 300, 300 }, false, false, false);
    DrawTwoSpinners();
    End();
    gKeyPressed = 0;

    CHECK(gSpinnerValueA != 10, "active spinner receives keyboard input");
    CHECK(gSpinnerValueB == 20, "inactive spinner does not receive keyboard input");

    // The first spinner already committed via ENTER, so clicking the second starts it
    PressRelease(RAYGUI_CLITERAL(Vector2){ 60, 55 }, DrawTwoSpinners);
    CHECK(GuiIsEditing(), "clicking another spinner starts editing when no editor is active");

    // The first spinner has been committed and clamped; from now on it must stay unchanged
    int valueA = gSpinnerValueA;

    gCharPressed = '7';
    Begin(RAYGUI_CLITERAL(Vector2){ 300, 300 }, false, false, false);
    DrawTwoSpinners();
    End();
    gCharPressed = 0;

    gKeyPressed = KEY_ENTER;
    Begin(RAYGUI_CLITERAL(Vector2){ 300, 300 }, false, false, false);
    DrawTwoSpinners();
    End();
    gKeyPressed = 0;

    CHECK(gSpinnerValueA == valueA, "committed spinner no longer receives keyboard input");
    CHECK(gSpinnerValueB != 20, "newly focused spinner receives keyboard input");
}

static void TestOneDiscreteTriggerPerFrame(void)
{
    ResetGui();
    gLowerClicks = 0;
    gUpperClicks = 0;
    gButtonClicks = 0;

    Begin(RAYGUI_CLITERAL(Vector2){ 60, 50 }, true, true, false);
    DrawOverlappingButtons();
    End();

    Begin(RAYGUI_CLITERAL(Vector2){ 60, 50 }, false, false, true);
    // Two independent controls under the pointer: only the captured one may return
    DrawOverlappingButtons();
    End();

    CHECK((gUpperClicks == 1) && (gLowerClicks == 0), "only the captured control returns a discrete result");
}

//----------------------------------------------------------------------------------
// Phase 2: explicit input, contexts and routing
//----------------------------------------------------------------------------------

static int gCtxClicksA = 0;
static int gCtxClicksB = 0;
static int gCtxSliderResult = RESULT_NONE;
static float gCtxSliderValue = 0.0f;

static void DrawCtxButtonA(void)
{
    if (GuiButton(RAYGUI_CLITERAL(Rectangle){ 10, 10, 60, 30 }, "A")) gCtxClicksA++;
}

static void DrawCtxButtonB(void)
{
    if (GuiButton(RAYGUI_CLITERAL(Rectangle){ 210, 10, 60, 30 }, "B")) gCtxClicksB++;
}

static void DrawCtxLeftSlider(void)
{
    gCtxSliderResult = GuiSlider(RAYGUI_CLITERAL(Rectangle){ 10, 10, 80, 20 }, NULL, NULL, &gCtxSliderValue, 0.0f, 1.0f);
}

static void DrawCtxRightButton(void)
{
    if (GuiButton(RAYGUI_CLITERAL(Rectangle){ 120, 10, 60, 30 }, "B")) gCtxClicksB++;
}

static void DrawCtxRightSlider(void)
{
    gCtxSliderResult = GuiSlider(RAYGUI_CLITERAL(Rectangle){ 120, 10, 80, 20 }, NULL, NULL, &gCtxSliderValue, 0.0f, 1.0f);
}

static void DrawCtxLeftUI(bool slider)
{
    if (slider) DrawCtxLeftSlider();
    else DrawCtxButtonA();
}

static void TestExplicitInputClick(void)
{
    ResetGui();
    gButtonClicks = 0;
    GuiContext ctx = { 0 };

    BeginContext(&ctx, RAYGUI_CLITERAL(Vector2){ 10, 10 }, true, true, false);
    DrawSingleButton();
    GuiEnd();
    CHECK(ctx.pointerCaptured, "press over a control is reported as captured at GuiEnd");

    BeginContext(&ctx, RAYGUI_CLITERAL(Vector2){ 10, 10 }, true, false, false);
    DrawSingleButton();
    GuiEnd();

    BeginContext(&ctx, RAYGUI_CLITERAL(Vector2){ 10, 10 }, false, false, true);
    DrawSingleButton();
    GuiEnd();
    CHECK(gButtonClicks == 1, "explicit context click is delivered on release");

    BeginContext(&ctx, RAYGUI_CLITERAL(Vector2){ 10, 10 }, false, false, false);
    DrawSingleButton();
    GuiEnd();
    CHECK(!ctx.pointerCaptured, "idle frame after release is not captured");
}

static void TestMultiContextIndependentPointers(void)
{
    ResetGui();
    GuiContext left = { 0 };
    GuiContext right = { 0 };
    gCtxClicksA = 0;
    gCtxClicksB = 0;

    BeginContext(&left, RAYGUI_CLITERAL(Vector2){ 20, 20 }, true, true, false);
    DrawCtxLeftUI(false);
    GuiEnd();
    BeginContext(&right, RAYGUI_CLITERAL(Vector2){ 140, 20 }, true, true, false);
    DrawCtxRightButton();
    GuiEnd();
    CHECK(left.pointerCaptured && right.pointerCaptured, "each context captures its own pointer");

    BeginContext(&left, RAYGUI_CLITERAL(Vector2){ 20, 20 }, true, false, false);
    DrawCtxLeftUI(false);
    GuiEnd();
    BeginContext(&right, RAYGUI_CLITERAL(Vector2){ 140, 20 }, true, false, false);
    DrawCtxRightButton();
    GuiEnd();

    BeginContext(&left, RAYGUI_CLITERAL(Vector2){ 20, 20 }, false, false, true);
    DrawCtxLeftUI(false);
    GuiEnd();
    BeginContext(&right, RAYGUI_CLITERAL(Vector2){ 140, 20 }, false, false, true);
    DrawCtxRightButton();
    GuiEnd();

    CHECK(gCtxClicksA == 1, "left context receives its own pointer");
    CHECK(gCtxClicksB == 1, "right context receives its own pointer");
}

static void TestContextCaptureStaysRouted(void)
{
    ResetGui();
    GuiContext left = { 0 };
    GuiContext right = { 0 };
    gCtxClicksA = 0;
    gCtxClicksB = 0;
    gCtxSliderValue = 0.2f;

    BeginContext(&left, RAYGUI_CLITERAL(Vector2){ 20, 15 }, true, true, false);
    DrawCtxLeftUI(true);
    GuiEnd();
    BeginContext(&right, RAYGUI_CLITERAL(Vector2){ 140, 20 }, false, false, false);
    DrawCtxRightButton();
    GuiEnd();

    // The host keeps routing the held pointer to the left context even outside its bounds
    BeginContext(&left, RAYGUI_CLITERAL(Vector2){ 150, 15 }, true, false, false);
    DrawCtxLeftUI(true);
    GuiEnd();
    CHECK(left.pointerCaptured, "a dragged pointer stays captured by its context");

    BeginContext(&right, RAYGUI_CLITERAL(Vector2){ 140, 20 }, false, false, false);
    DrawCtxRightButton();
    GuiEnd();

    CHECK(gCtxSliderValue > 0.2f, "context keeps updating while the pointer leaves its bounds");

    BeginContext(&left, RAYGUI_CLITERAL(Vector2){ 150, 15 }, false, false, true);
    DrawCtxLeftUI(true);
    GuiEnd();

    CHECK(gCtxClicksB == 0, "another context never sees a pointer owned by the first one");
}

static void TestPointerCapturedWriteBack(void)
{
    ResetGui();
    GuiContext ctx = { 0 };

    BeginContext(&ctx, RAYGUI_CLITERAL(Vector2){ 500, 500 }, true, true, false);
    DrawSingleButton();
    GuiEnd();
    CHECK(!ctx.pointerCaptured, "pressing empty space is not captured");

    BeginContext(&ctx, RAYGUI_CLITERAL(Vector2){ 10, 10 }, true, true, false);
    DrawSingleButton();
    GuiEnd();
    CHECK(ctx.pointerCaptured, "pressing a control is captured");

    BeginContext(&ctx, RAYGUI_CLITERAL(Vector2){ 60, 10 }, true, false, false);
    DrawSingleButton();
    GuiEnd();
    CHECK(ctx.pointerCaptured, "captured stays true across the drag threshold");

    BeginContext(&ctx, RAYGUI_CLITERAL(Vector2){ 60, 10 }, false, false, true);
    DrawSingleButton();
    GuiEnd();
    CHECK(ctx.pointerCaptured, "release frame still belongs to the holder");

    BeginContext(&ctx, RAYGUI_CLITERAL(Vector2){ 60, 10 }, false, false, false);
    DrawSingleButton();
    GuiEnd();
    CHECK(!ctx.pointerCaptured, "capture is cleared on the following idle frame");
}

static int gCtxTextResult = RESULT_NONE;

static void DrawCtxTextBox(void)
{
    gCtxTextResult = GuiTextBox(RAYGUI_CLITERAL(Rectangle){ 0, 0, 120, 30 }, gTextBoxText, 32);
}

static void TestContextModalGetsNextTouch(void)
{
    ResetGui();
    GuiContext left = { 0 };
    GuiContext right = { 0 };
    gCtxClicksB = 0;
    gCtxTextResult = RESULT_NONE;
    strcpy(gTextBoxText, "abc");

    BeginContext(&left, RAYGUI_CLITERAL(Vector2){ 10, 10 }, true, true, false);
    DrawCtxTextBox();
    GuiEnd();

    BeginContext(&left, RAYGUI_CLITERAL(Vector2){ 10, 10 }, false, false, true);
    DrawCtxTextBox();
    GuiEnd();
    CHECK(left.editId != 0, "left text box is editing");

    // The host routes the outside pointer to the editing context, not to the sibling one
    BeginContext(&left, RAYGUI_CLITERAL(Vector2){ 140, 20 }, true, true, false);
    DrawCtxTextBox();
    GuiEnd();
    CHECK(left.pointerCaptured, "modal interception reports the pointer as captured");

    BeginContext(&right, RAYGUI_CLITERAL(Vector2){ 500, 500 }, false, false, false);
    DrawCtxRightButton();
    GuiEnd();

    BeginContext(&left, RAYGUI_CLITERAL(Vector2){ 140, 20 }, false, false, true);
    DrawCtxTextBox();
    GuiEnd();

    BeginContext(&right, RAYGUI_CLITERAL(Vector2){ 500, 500 }, false, false, false);
    DrawCtxRightButton();
    GuiEnd();

    CHECK(gCtxTextResult == RESULT_PRESSED, "editing context receives the outside press and commits");
    CHECK(gCtxClicksB == 0, "sibling context never sees a pointer owned by the modal context");
}

static void TestCancelAndReleaseCapture(void)
{
    ResetGui();
    gButtonClicks = 0;

    // Press then cancel: release must not trigger
    Begin(RAYGUI_CLITERAL(Vector2){ 10, 10 }, true, true, false);
    DrawSingleButton();
    End();
    GuiCancel(NULL);

    CHECK(GuiGetCapturedId() == 0, "GuiCancel() clears the capture");

    Begin(RAYGUI_CLITERAL(Vector2){ 10, 10 }, false, false, true);
    DrawSingleButton();
    End();

    CHECK(gButtonClicks == 0, "GuiCancel() prevents the release from triggering");

    // Press then release capture explicitly: release must not trigger either
    Begin(RAYGUI_CLITERAL(Vector2){ 10, 10 }, true, true, false);
    DrawSingleButton();
    End();
    GuiReleaseCapture(NULL);

    Begin(RAYGUI_CLITERAL(Vector2){ 10, 10 }, false, false, true);
    DrawSingleButton();
    End();

    CHECK(gButtonClicks == 0, "GuiReleaseCapture() prevents the release from triggering");

    // Cancel also clears text editing, leaving the buffer untouched
    ResetGui();
    strcpy(gTextBoxText, "abc");
    PressRelease(RAYGUI_CLITERAL(Vector2){ 10, 10 }, DrawTextBoxOnly);
    CHECK(GuiIsEditing(), "text box is editing before cancel");

    GuiCancel(NULL);
    CHECK(!GuiIsEditing(), "GuiCancel() clears the text editor");
    CHECK(strcmp(gTextBoxText, "abc") == 0, "GuiCancel() leaves the text buffer untouched");
}

static void TestDragThresholdConfig(void)
{
    ResetGui();
    gSliderValue = 0.2f;
    gSliderResult = RESULT_NONE;

    float previous = GuiGetDragThreshold();
    GuiSetDragThreshold(20.0f);
    CHECK(GuiGetDragThreshold() == 20.0f, "drag threshold can be queried");

    Begin(RAYGUI_CLITERAL(Vector2){ 20, 15 }, true, true, false);
    DrawSliderOnly();
    End();

    // 10 px movement is below the configured 20 px threshold
    Begin(RAYGUI_CLITERAL(Vector2){ 30, 15 }, true, false, false);
    DrawSliderOnly();
    End();

    CHECK(gSliderValue == 0.2f, "movement below the configured threshold does not drag");

    Begin(RAYGUI_CLITERAL(Vector2){ 30, 15 }, false, false, true);
    DrawSliderOnly();
    End();

    GuiSetDragThreshold(previous);
}

static void TestDefaultContextFrame(void)
{
    ResetGui();
    gCtxClicksA = 0;

    // GuiBegin(NULL) uses the built-in context; its fields are the pointer snapshot
    Begin(RAYGUI_CLITERAL(Vector2){ 20, 20 }, true, true, false);
    DrawCtxButtonA();
    End();
    CHECK(guiCapture.pointerCaptured, "default context reports captured pointer at GuiEnd");

    Begin(RAYGUI_CLITERAL(Vector2){ 20, 20 }, true, false, false);
    DrawCtxButtonA();
    End();

    Begin(RAYGUI_CLITERAL(Vector2){ 20, 20 }, false, false, true);
    DrawCtxButtonA();
    End();
    CHECK(gCtxClicksA == 1, "default context handles a full press/release");
}

static void TestContextCancelInsideFrame(void)
{
    ResetGui();
    GuiContext ctx = { 0 };
    gCtxClicksA = 0;

    BeginContext(&ctx, RAYGUI_CLITERAL(Vector2){ 20, 20 }, true, true, false);
    DrawCtxButtonA();
    GuiCancel(&ctx);
    DrawCtxButtonA();
    GuiEnd();

    CHECK(gCtxClicksA == 0, "cancelled press does not deliver a click");
    CHECK(!ctx.pointerCaptured, "cancelled context does not report captured pointer");
}

static void TestHostDrivenRelease(void)
{
    ResetGui();
    GuiContext ctx = { 0 };
    gCtxSliderValue = 0.2f;

    BeginContext(&ctx, RAYGUI_CLITERAL(Vector2){ 20, 15 }, true, true, false);
    DrawCtxLeftSlider();
    GuiEnd();
    CHECK(ctx.pointerCaptured, "slider press is captured");

    BeginContext(&ctx, RAYGUI_CLITERAL(Vector2){ 30, 15 }, true, false, false);
    DrawCtxLeftSlider();
    GuiEnd();

    // The host supplies the release event; no hidden "missing pointer" handling in raygui
    BeginContext(&ctx, RAYGUI_CLITERAL(Vector2){ 30, 15 }, false, false, true);
    DrawCtxLeftSlider();
    GuiEnd();

    BeginContext(&ctx, RAYGUI_CLITERAL(Vector2){ 30, 15 }, false, false, false);
    DrawCtxLeftSlider();
    CHECK(GuiGetCapturedId() == 0, "host-provided release clears the context capture");
    CHECK(!ctx.pointerCaptured, "idle frame after release is not captured");
    GuiEnd();
}

//----------------------------------------------------------------------------------
// Multiline TextBox tests
//----------------------------------------------------------------------------------
static char gMultiText[64] = "abcd\nef";
static int gMultiResult = RESULT_NONE;
static Rectangle gMultiContent = { 0 };
static int gMultiButtonClicks = 0;

static void DrawMultiTextBoxOnly(void)
{
    gMultiResult = GuiTextBoxMulti(RAYGUI_CLITERAL(Rectangle){ 0, 0, 140, 70 }, gMultiText, (int)sizeof(gMultiText), &gMultiContent);
}

static void DrawMultiTextBoxNullRect(void)
{
    gMultiResult = GuiTextBoxMulti(RAYGUI_CLITERAL(Rectangle){ 0, 0, 140, 70 }, gMultiText, (int)sizeof(gMultiText), NULL);
}

static void DrawMultiTextBoxOverButton(void)
{
    gMultiResult = GuiTextBoxMulti(RAYGUI_CLITERAL(Rectangle){ 0, 0, 140, 70 }, gMultiText, (int)sizeof(gMultiText), &gMultiContent);
    if (GuiButton(RAYGUI_CLITERAL(Rectangle){ 160, 0, 60, 30 }, NULL)) gMultiButtonClicks++;
}

static void TypeMultiKey(int key)
{
    gKeyPressed = key;
    Begin(RAYGUI_CLITERAL(Vector2){ 10, 10 }, false, false, false);
    DrawMultiTextBoxOnly();
    End();
    gKeyPressed = 0;
}

static void TestTextBoxMultiContentRect(void)
{
    ResetGui();
    gFontRecs[0].width = 8;
    gFontRecs[0].height = 10;
    strcpy(gMultiText, "a\nbcd");

    Begin(RAYGUI_CLITERAL(Vector2){ 0, 0 }, false, false, false);
    DrawMultiTextBoxOnly();
    End();

    CHECK((gMultiContent.x == 0.0f) && (gMultiContent.y == 0.0f), "contentRect starts at the control origin");
    CHECK(gMultiContent.width == 37.0f, "contentRect width is the widest line plus insets");
    CHECK(gMultiContent.height == 42.0f, "contentRect height counts every hard-broken line");

    GuiSetStyle(TEXTBOX, TEXT_READONLY, 1);
    Begin(RAYGUI_CLITERAL(Vector2){ 0, 0 }, false, false, false);
    DrawMultiTextBoxOnly();
    End();
    GuiSetStyle(TEXTBOX, TEXT_READONLY, 0);
    CHECK((gMultiContent.width == 37.0f) && (gMultiContent.height == 42.0f), "read-only frames still report contentRect");

    Begin(RAYGUI_CLITERAL(Vector2){ 0, 0 }, false, false, false);
    DrawMultiTextBoxNullRect();
    End();
    CHECK(gMultiResult == RESULT_NONE, "NULL contentRect is accepted");
}

static void TestTextBoxMultiCommit(void)
{
    ResetGui();
    gFontRecs[0].width = 8;
    strcpy(gMultiText, "ab");

    PressRelease(RAYGUI_CLITERAL(Vector2){ 23, 10 }, DrawMultiTextBoxOnly);
    CHECK(GuiIsEditing(), "multiline text box enters editing on a confirmed tap");

    TypeMultiKey(KEY_ENTER);
    CHECK(gMultiResult == RESULT_NONE, "ENTER does not commit a multiline text box");
    CHECK(strcmp(gMultiText, "ab\n") == 0, "ENTER inserts a line break at the cursor");

    TypeMultiKey(KEY_ESCAPE);
    CHECK(gMultiResult == RESULT_PRESSED, "ESCAPE commits a multiline text box");
    CHECK(!GuiIsEditing(), "ESCAPE leaves multiline edit mode");
}

static void TestTextBoxMultiCtrlEnter(void)
{
    ResetGui();
    strcpy(gMultiText, "xy");

    PressRelease(RAYGUI_CLITERAL(Vector2){ 23, 10 }, DrawMultiTextBoxOnly);
    gKeyDown = KEY_LEFT_CONTROL;
    gKeyPressed = KEY_ENTER;
    Begin(RAYGUI_CLITERAL(Vector2){ 10, 10 }, false, false, false);
    DrawMultiTextBoxOnly();
    End();
    gKeyPressed = 0;
    gKeyDown = 0;

    CHECK(strcmp(gMultiText, "xy") == 0, "Ctrl+ENTER does not insert a line break");
    CHECK(gMultiResult == RESULT_PRESSED, "Ctrl+ENTER commits a multiline text box");
}

static void TestTextBoxMultiVerticalCursor(void)
{
    ResetGui();
    gFontRecs[0].width = 8;
    strcpy(gMultiText, "abcd\nef");

    PressRelease(RAYGUI_CLITERAL(Vector2){ 23, 32 }, DrawMultiTextBoxOnly);
    TypeMultiKey(KEY_UP);
    gCharPressed = 'X';
    Begin(RAYGUI_CLITERAL(Vector2){ 10, 10 }, false, false, false);
    DrawMultiTextBoxOnly();
    End();
    gCharPressed = 0;
    CHECK(strcmp(gMultiText, "abXcd\nef") == 0, "UP keeps the desired column on the previous line");

    TypeMultiKey(KEY_DOWN);
    gCharPressed = 'Y';
    Begin(RAYGUI_CLITERAL(Vector2){ 10, 10 }, false, false, false);
    DrawMultiTextBoxOnly();
    End();
    gCharPressed = 0;
    CHECK(strcmp(gMultiText, "abXcd\nefY") == 0, "DOWN keeps the desired column on the next line");
}

static void TestTextBoxMultiClickXAndVerticalColumn(void)
{
    ResetGui();
    gFontRecs[0].width = 8;
    strcpy(gMultiText, "abcdefgh\ncd");

    Rectangle textBounds = GetTextBounds(TEXTBOX, RAYGUI_CLITERAL(Rectangle){ 0, 0, 140, 70 });
    float scale = (float)GuiGetStyle(DEFAULT, TEXT_SIZE)/(float)guiFont.baseSize;
    float glyphWidth = (float)gFontRecs[0].width*scale;
    int linePitch = GuiGetStyle(DEFAULT, TEXT_SIZE) + GuiGetStyle(DEFAULT, TEXT_LINE_SPACING);

    // Start editing, then click after the first glyph on the short second line
    PressRelease(RAYGUI_CLITERAL(Vector2){ 10, 10 }, DrawMultiTextBoxOnly);
    PressRelease(RAYGUI_CLITERAL(Vector2){ textBounds.x + glyphWidth, textBounds.y + (float)linePitch }, DrawMultiTextBoxOnly);

    // A longer first line must not collapse the desired column to zero
    TypeMultiKey(KEY_UP);
    gCharPressed = 'X';
    Begin(RAYGUI_CLITERAL(Vector2){ 10, 10 }, false, false, false);
    DrawMultiTextBoxOnly();
    End();
    gCharPressed = 0;

    CHECK(strcmp(gMultiText, "aXbcdefgh\ncd") == 0, "click X on a short line keeps that column when moving up");
}

static void TestTextBoxMultiClickAndDelete(void)
{
    ResetGui();
    gFontRecs[0].width = 8;
    strcpy(gMultiText, "ab\ncd");

    PressRelease(RAYGUI_CLITERAL(Vector2){ 10, 10 }, DrawMultiTextBoxOnly);
    PressRelease(RAYGUI_CLITERAL(Vector2){ 23, 10 }, DrawMultiTextBoxOnly);
    TypeMultiKey(KEY_DELETE);

    CHECK(strcmp(gMultiText, "abcd") == 0, "DELETE at a line end merges two lines");
}

static void TestTextBoxMultiOutsideCommit(void)
{
    ResetGui();
    gFontRecs[0].width = 8;
    strcpy(gMultiText, "a\nb");
    gMultiButtonClicks = 0;

    PressRelease(RAYGUI_CLITERAL(Vector2){ 10, 10 }, DrawMultiTextBoxOverButton);
    CHECK(GuiIsEditing(), "multiline editor owns the modal focus");

    PressRelease(RAYGUI_CLITERAL(Vector2){ 180, 10 }, DrawMultiTextBoxOverButton);
    CHECK(gMultiResult == RESULT_PRESSED, "outside click commits the multiline editor on release");
    CHECK(gMultiButtonClicks == 0, "outside click does not activate the control underneath");
}

static void TestTextBoxMultiPaste(void)
{
    ResetGui();
    strcpy(gMultiText, "a");

    PressRelease(RAYGUI_CLITERAL(Vector2){ 10, 10 }, DrawMultiTextBoxOnly);
    gClipboardText = "X\nY";
    gKeyDown = KEY_LEFT_CONTROL;
    gKeyPressed = KEY_V;
    Begin(RAYGUI_CLITERAL(Vector2){ 10, 10 }, false, false, false);
    DrawMultiTextBoxOnly();
    End();
    gKeyPressed = 0;
    gKeyDown = 0;
    gClipboardText = NULL;

    CHECK(strcmp(gMultiText, "aX\nY") == 0, "pasted line breaks are inserted as new lines");
}

int main(void)
{
    GuiLoadStyleDefault();

    TestTopmostWins();
    TestEmptyPressDoesNotClick();
    TestThresholdClickAndDrag();
    TestReleaseOutsideCancels();
    TestContinuousDragOutside();
    TestSliderThreshold();
    TestSliderQuickClick();
    TestDirectionArbitration();
    TestHoverOwnership();
    TestTextBoxCommit();
    TestTextBoxOutsideCommit();
    TestModalDragKeepsCapture();
    TestTextBoxExclusiveInput();
    TestTextBoxMultiContentRect();
    TestTextBoxMultiCommit();
    TestTextBoxMultiCtrlEnter();
    TestTextBoxMultiVerticalCursor();
    TestTextBoxMultiClickXAndVerticalColumn();
    TestTextBoxMultiClickAndDelete();
    TestTextBoxMultiOutsideCommit();
    TestTextBoxMultiPaste();
    TestValueBox();
    TestValueBoxParseOnCommit();
    TestValueBoxFloat();
    TestValueBoxLimits();
    TestValueBoxFocusSwitchKeepsPendingText();
    TestValueBoxChainedFocus();
    TestDropdownBlocksTextBoxUnderneath();
    TestSpinnerValueBox();
    TestSpinnerArrowWhileEditing();
    TestSpinnerTakesFocusFromTextBox();
    TestTwoSpinnersExclusiveInput();
    TestDropdownModal();
    TestDropdownLockedModal();
    TestLockBlocksContinuousAndTextControls();
    TestComboBoxSelector();
    TestScrollPanelWheel();
    TestScrollPanelContentDrag();
    TestScrollPanelSlowContentDrag();
    TestGridDoesNotTrigger();
    TestOneDiscreteTriggerPerFrame();
    TestExplicitInputClick();
    TestMultiContextIndependentPointers();
    TestContextCaptureStaysRouted();
    TestPointerCapturedWriteBack();
    TestContextModalGetsNextTouch();
    TestCancelAndReleaseCapture();
    TestDragThresholdConfig();
    TestDefaultContextFrame();
    TestContextCancelInsideFrame();
    TestHostDrivenRelease();

    printf("%d checks, %d failures\n", gChecks, gFailures);
    return (gFailures == 0)? 0 : 1;
}
