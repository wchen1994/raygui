/*******************************************************************************************
*
*   raygui - host-side pointer adapter for the examples
*
*   raygui takes one pointer per GuiContext. Reading an input device and deciding which
*   pointer goes to which context belongs to the application, not to raygui. This header
*   shows the minimal raylib-to-GuiContext adapter; copy/adapt it in your own project.
*
*   USAGE (include after raygui.h):
*
*       static GuiContext gui = { 0 };
*       ...
*       GuiHostBeginMouse(&gui);
*       ... draw controls ...
*       GuiEnd();
*       if (gui.pointerCaptured) { ... }  // UI held the pointer this frame
*
*   LICENSE: zlib/libpng
*
**********************************************************************************************/

#ifndef RAYGUI_HOST_INPUT_H
#define RAYGUI_HOST_INPUT_H

// Fill a caller-owned context from the raylib mouse and start a GUI frame.
// Multi-pointer/touch routing is done by calling this once per pointer with its own
// GuiContext and its own draw pass; raygui never arbitrates between pointers.
static void GuiHostBeginMouse(GuiContext *ctx)
{
    ctx->pointerPosition = GetMousePosition();
    ctx->pointerPressed = IsMouseButtonPressed(MOUSE_LEFT_BUTTON);
    ctx->pointerReleased = IsMouseButtonReleased(MOUSE_LEFT_BUTTON);
    ctx->pointerDown = IsMouseButtonDown(MOUSE_LEFT_BUTTON);

    GuiBegin(ctx);
}

#endif      // RAYGUI_HOST_INPUT_H
