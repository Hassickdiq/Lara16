#pragma once
#include "raylib.h"

struct MOUSE
{	
	Vector2 dt;
	U8 dtx;
	U8 dty;
	U8 btn;
	int irq = 2;
};
