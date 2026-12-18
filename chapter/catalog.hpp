#pragma once
namespace p21 {
struct Row{int id,hp,mp;};
inline constexpr Row catalog[]={
#include "../private/catalog.inc"
};
}
