// From GoodLoader, by xS3Cx (GPL-3.0), itself made from VIModLoader 0.34. Modified in 2027. See THIRD-PARTY.md.
// The function table every type description of this library points to. By itself and without type information: clang loses its way when it is to describe the type
// that describes types.
#include "std.h"

type_info::~type_info() {}
__attribute__((used)) static type_info g_brings_the_table{};
