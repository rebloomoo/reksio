#pragma once
// CMC_Canvas_Runner::save / CMC_CanvasObserver_Runner::save of riwc and ric (riwc, ric): savescale_riwc_ric.cpp
namespace bloomoo::formats {
struct Bitmap;
}

namespace bloomoo::objects {

// GameProfile::canvasSaveScaleDbl: true when the dll then deletes the canvas's own CCanvas (no crop)
bool canvasSaveScaleRiwc(formats::Bitmap& target, double sx, double sy, bool isCopy);
// GameProfile::observerSaveScaleDbl
void observerSaveScaleRiwc(formats::Bitmap& copy, double sx, double sy);

}
