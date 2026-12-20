namespace bloomoo::objects {

// CAnimo::SetEventFrame 0x100adfa0 (RiKWA): the frame's dx, dy added, the sum kept in +0x258, +0x25c
// for rotateRZ, then added once more. the frame extra block's Scale call in the same place has no
// file to run on: none of the game's .ann has the block (CAnimo::Load3 0x100aa650)
void frameOffsetRikwa(int& px, int& py, int& baseX, int& baseY, int dx, int dy) {
    px += dx;
    baseX = px;
    py += dy;
    baseY = py;
    px += dx;
    py += dy;
}

// CAnimo6::rotateRZ 0x100b0540 (RiKWA): the base plus what the frame's rotateRZ gives, and
// CGraphicsObject::rotateRZ 0x100135a0 gives 0, 0 whatever the angle
void animoRotateRZRikwa(int& px, int& py, int baseX, int baseY) {
    px = baseX;
    py = baseY;
}

}
