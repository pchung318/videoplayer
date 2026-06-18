#include <stdint.h>
#include <stdio.h>

#include <memory>

#include "videoData.h"

static PictureData<DataPtr> makePlanar16Frame()
{
  PictureData<DataPtr> pd;
  pd.packing_format = GLvideo::V16P;
  pd.chroma_format = GLvideo::Cr420;
  setPlaneDimensions(*(PictureData<void>*) &pd, GLvideo::V16P,
      GLvideo::Cr420, 4, 2);

  pd.plane[0].data = std::shared_ptr<DataPtr>(
      new DataPtr_valloc(sizeofFrame(GLvideo::V16P, GLvideo::Cr420, 4, 2)));
  uint8_t* ptr = (uint8_t*) pd.plane[0].data->ptr;
  for (unsigned i = 1; i < pd.plane.size(); i++)
  {
    ptr += pd.plane[i - 1].length;
    pd.plane[i].data = std::shared_ptr<DataPtr>(new DataPtr_alias(ptr));
  }
  return pd;
}

static int expectByte(uint8_t actual, uint8_t expected, const char* name)
{
  if (actual != expected)
  {
    fprintf(stderr, "%s: expected 0x%02x got 0x%02x\n",
        name, expected, actual);
    return 1;
  }
  return 0;
}

int main()
{
  PictureData<DataPtr> pd = makePlanar16Frame();
  uint16_t* y = (uint16_t*) pd.plane[0].data->ptr;
  y[0] = 0x0000;
  y[1] = 0x4000;
  y[2] = 0x8000;
  y[3] = 0xffc0;

  convertPlanar16toPlanar8(pd);

  uint8_t* out = (uint8_t*) pd.plane[0].data->ptr;
  int failed = 0;
  failed += expectByte(out[0], 0x00, "black sample");
  failed += expectByte(out[1], 0x40, "quarter sample");
  failed += expectByte(out[2], 0x80, "mid sample");
  failed += expectByte(out[3], 0xff, "white sample");
  return failed ? 1 : 0;
}
