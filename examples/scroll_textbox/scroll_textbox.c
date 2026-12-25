/*******************************************************************************************
*
*   raygui - ScrollPanel + GuiTextBoxMulti() demo
*
*   TEST CONTROLS:
*       - GuiScrollPanel()
*       - GuiTextBoxMulti()
*
*   DEPENDENCIES:
*       raylib 6.1-dev      - Windowing/input management and drawing
*       raygui 5.1-dev      - Immediate-mode GUI controls with custom styling and icons
*
*   COMPILATION (Windows - MinGW):
*       gcc -o $(NAME_PART).exe $(FILE_NAME) -I../../src -I../.. -lraylib -lopengl32 -lgdi32 -std=c99
*
*   COMPILATION (Linux - gcc):
*       gcc -o $(NAME_PART) $(FILE_NAME) -I../../src -I../.. -lraylib -lGL -lm -lpthread -ldl -lrt -lX11 -std=c99
*
*   LICENSE: zlib/libpng
*
**********************************************************************************************/

#include "raylib.h"

#define RAYGUI_IMPLEMENTATION
#include "../../src/raygui.h"
#include "../raygui_host_input.h"

#define TEXT_BUFFER_SIZE    2048

static GuiContext guiContext = { 0 };

int main(void)
{
    const int screenWidth = 800;
    const int screenHeight = 800;

    InitWindow(screenWidth, screenHeight, "raygui - ScrollPanel + GuiTextBoxMulti()");

    char text[TEXT_BUFFER_SIZE] =
        "This is a multiline TextBox inside a ScrollPanel.\n"
        "\n"
        "Type normally: ENTER inserts a new line.\n"
        "Ctrl+ENTER or ESC commits the edit.\n"
        "UP/DOWN keep the desired column across lines.\n"
        "\n"
        "The ScrollPanel content size comes from the\n"
        "contentRect written by GuiTextBoxMulti().\n"
        "\n"
        "Add more lines to grow the content height.\n"
        "The vertical scrollbar follows automatically.\n";

    Rectangle panelBounds = { 40, 40, 440, 120 };
    Rectangle textContent = { 0 };      // Output of GuiTextBoxMulti(), consumed as ScrollPanel content
    Rectangle view = { 0 };
    Vector2 scroll = { 0 };
    bool autoHeight = true;

    GuiSetStyle(DEFAULT, TEXT_SIZE, 16);
    GuiSetStyle(DEFAULT, TEXT_LINE_SPACING, 3);

    SetTargetFPS(60);

    while (!WindowShouldClose())
    {
        BeginDrawing();

            ClearBackground(RAYWHITE);

            GuiHostBeginMouse(&guiContext);

            GuiCheckBox((Rectangle){ 40, 712, 20, 20 }, "AUTO HEIGHT (bounds.height follows contentRect.height)", &autoHeight);

            // ScrollPanel bounds auto-height: contentRect already includes the TextBox insets,
            // so only the panel border (and a possible horizontal scrollbar) must be added.
            if (autoHeight)
            {
                float panelBorder = (float)GuiGetStyle(DEFAULT, BORDER_WIDTH);
                float innerWidth = panelBounds.width - 2*panelBorder;
                float horizontalBar = (textContent.width > innerWidth)? (float)GuiGetStyle(LISTVIEW, SCROLLBAR_WIDTH) : 0.0f;
                float desiredHeight = textContent.height + 2*panelBorder + horizontalBar;
                float maxHeight = (float)(screenHeight - (int)panelBounds.y - 160);

                if (desiredHeight < 80.0f) desiredHeight = 80.0f;
                if (desiredHeight > maxHeight) desiredHeight = maxHeight;
                panelBounds.height = desiredHeight;
            }

            // ScrollPanel only uses content width/height for scrollbar ranges and wheel speed.
            // Keep the content at least as large as the panel interior so the view does not
            // shrink below the visible area when the text is short.
            Rectangle scrollContent = { 0 };
            float innerWidth = panelBounds.width - 2*GuiGetStyle(DEFAULT, BORDER_WIDTH);
            float innerHeight = panelBounds.height - 2*GuiGetStyle(DEFAULT, BORDER_WIDTH);
            scrollContent.width = (textContent.width > innerWidth)? textContent.width : innerWidth;
            scrollContent.height = (textContent.height > innerHeight)? textContent.height : innerHeight;

            // textContent is written by GuiTextBoxMulti() at the end of the previous frame,
            // so the scrollbar range follows the text height with one frame of latency.
            //GuiScrollPanel(panelBounds, "MULTILINE TEXT", scrollContent, &scroll, &view);
            GuiScrollPanel(panelBounds, NULL, scrollContent, &scroll, &view);

            // Draw the editor at the scrolled content origin and clip it to the panel view.
            Rectangle textBounds = {
                view.x + scroll.x,
                view.y + scroll.y,
                scrollContent.width,
                scrollContent.height
            };

            BeginScissorMode((int)view.x, (int)view.y, (int)view.width, (int)view.height);
            GuiSetScissor(view);
                GuiTextBoxMulti(textBounds, text, TEXT_BUFFER_SIZE, &textContent);
            GuiSetScissor((Rectangle){ 0 });
            EndScissorMode();

            GuiEnd();

            DrawText(TextFormat("contentRect: %.0f x %.0f   panel.height: %.0f", textContent.width, textContent.height, panelBounds.height), 40, 658, 16, DARKGRAY);
            DrawText(TextFormat("scroll: %.0f, %.0f", scroll.x, scroll.y), 40, 682, 16, DARKGRAY);
            DrawText("Click a line to place the caret. ENTER = new line, Ctrl+ENTER/ESC = commit.", 40, 740, 14, GRAY);

        EndDrawing();
    }

    CloseWindow();

    return 0;
}
