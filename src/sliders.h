// The sliders of the game's own avatar editor: which of the 60 values each one is, for a man and for a woman (the same shape has another place
// in the list there), and what it does, seen from the points of the face that it moves.
#pragma once
#include <stdint.h>
struct FaceSlider { uint8_t at, her; const char *name; };
struct FacePart { const char *name; int n; FaceSlider s[12]; };
static const FacePart FACE_PARTS[6] = {
    { "Forehead and brows", 7, { { 46, 28, "Outer brow depth" }, { 48, 38, "Inner brow depth" }, { 41, 53, "Temple width" }, { 0, 16, "Inner brow height" }, { 13, 3, "Middle brow height" }, { 30, 22, "Outer brow height" }, { 53, 25, "Brow spacing" } } },
    { "Eyes", 6, { { 8, 20, "Eye height" }, { 37, 42, "Eye spacing" }, { 56, 32, "Eye depth" }, { 29, 59, "Eyelid height" }, { 38, 17, "Eye size" }, { 59, 30, "Under the eyes" } } },
    { "Nose", 11, { { 4, 6, "Nose length" }, { 33, 58, "Nose height" }, { 23, 24, "Bridge depth" }, { 14, 57, "Bridge width" }, { 54, 44, "Middle depth" }, { 6, 33, "Middle width" }, { 10, 34, "Tip height" }, { 27, 52, "Tip length" }, { 32, 10, "Tip width" }, { 11, 1, "Nostril height" }, { 25, 36, "Nostril width" } } },
    { "Cheeks", 6, { { 17, 49, "Cheekbone width" }, { 44, 13, "Cheekbone depth" }, { 21, 9, "Upper cheeks" }, { 50, 41, "Middle cheeks" }, { 26, 15, "Outer cheeks" }, { 58, 5, "Lower cheeks" } } },
    { "Mouth", 7, { { 9, 29, "Mouth height" }, { 2, 40, "Mouth width" }, { 40, 12, "Mouth depth" }, { 15, 43, "Upper lip" }, { 1, 54, "Lower lip" }, { 16, 27, "Corner height" }, { 7, 18, "Below the corners" } } },
    { "Chin and jaw", 12, { { 20, 8, "Lower face height" }, { 49, 37, "Lower face sideways" }, { 31, 48, "Lower face depth" }, { 47, 56, "Chin height" }, { 12, 39, "Chin depth" }, { 55, 11, "Chin width" }, { 34, 19, "Jaw width" }, { 51, 55, "Under the chin" }, { 5, 35, "Jaw corner height" }, { 43, 26, "Jaw corner width" }, { 57, 46, "Jaw corner depth" }, { 42, 7, "Face width" } } },
};
