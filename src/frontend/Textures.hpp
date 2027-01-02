#pragma once
#include "frontend/Gl.hpp"

// Textures that repeat without a seam, calculated at the start. Red and green: slope, blue: height.
GLuint rockTexture();  // broken blocks and cracks
GLuint gravelTexture();  // small round stones, of several sizes
GLuint softTexture();  // drifts of snow, sand, earth, waves
