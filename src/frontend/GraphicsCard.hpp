#pragma once
#include <string>

// Is there a dedicated graphics card? It decides between the simple and the high quality of Renderer.

// True for a dedicated card, false for a chip inside the processor or a drawing without any chip.
// The names are those of OpenGL: GL_VENDOR and GL_RENDERER.
bool isDedicatedCard(const std::string& vendor, const std::string& renderer);

// On a computer with both (many laptops), asks the system to use the dedicated card. To be called
// before the window exists. Does nothing if it is the only card, or already the main one.
void preferDedicatedCard();
