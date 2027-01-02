// From GoodLoader, by xS3Cx (GPL-3.0), itself made from VIModLoader 0.34. Modified in 2027. See THIRD-PARTY.md.
#pragma once

namespace vp {
namespace pe {
void cxx_announce(); // msvcp140.dll is there from now on
void* cxx_find(const char* name); // a function or an object of our C++ library, which starts when it is asked for the first time
}
}
