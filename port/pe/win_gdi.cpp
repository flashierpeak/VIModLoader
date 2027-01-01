#include "win_gdi.h"

#include "host_api.h"

#include "win.h"
#include "../web/font.h"
extern "C" const uint8_t vp_letters_400[],vp_letters_700[];


namespace vp {
namespace pe {
namespace {

enum : uint32_t { kDc = 0x56504443, kBitmap = 0x5650424d };
struct Bitmap { uint32_t magic; Bits bits; bool selected, dead; };
constexpr uint32_t kFont=0x56464E54;
struct TitleFont { uint32_t magic; int size,weight,refs; bool dead; };
TitleFont defaultFont{kFont,16,400,0,false};
struct Dc { uint32_t magic; Bitmap* bitmap; TitleFont* font; uint32_t color; int background; };
Bitmap g_stock{kBitmap, {}, false, false};

template <class T> T* as(void* p, uint32_t magic) {
    T* const t = static_cast<T*>(p);
    return t && host_readable(reinterpret_cast<uint64_t>(p), sizeof(T)) && t->magic == magic ? t : nullptr;
}
template <class T> void bury(T* t) { t->magic = 0, free(t); }

void* CreateCompatibleDC(void*) {
    Dc* const dc = static_cast<Dc*>(malloc(sizeof(Dc)));
    if (dc) *dc = {kDc, &g_stock,&defaultFont,0,2};
    return dc;
}
void release(Bitmap* b) {
    b->selected = false;
    if (b->dead) free(b->bits.px), bury(b);
}
void unselect(TitleFont* f){
    if(f && f!=&defaultFont && --f->refs==0 && f->dead)bury(f);
}
int DeleteDC(void* p) {
    Dc* const dc = as<Dc>(p, kDc);
    if (!dc) return 0;
    if (dc->bitmap != &g_stock) release(dc->bitmap);
    unselect(dc->font);
    bury(dc);
    return 1;
}
void* SelectObject(void* p, void* object) {
    Dc* const dc = as<Dc>(p, kDc);
    Bitmap* const b = as<Bitmap>(object, kBitmap);
    if(dc && !b){
        TitleFont* f=as<TitleFont>(object,kFont);
        if(!f || f->dead)return nullptr;
        TitleFont* prev=dc->font;
        const bool gone=prev->dead;
        if(f!=&defaultFont)++f->refs;
        dc->font=f;
        unselect(prev);
        return gone?nullptr:prev;
    }
    if (!dc || !b) return nullptr;
    Bitmap* const before = dc->bitmap;
    if (before != &g_stock) before->selected = false;
    dc->bitmap = b;
    b->selected = b != &g_stock;
    return before;
}
int DeleteObject(void* object) {
    Bitmap* const b = as<Bitmap>(object, kBitmap);
    if(!b){
        TitleFont* f=as<TitleFont>(object,kFont);
        if(!f || f==&defaultFont)return 0;
        f->dead=true;
        if(!f->refs)bury(f);
        return 1;
    }
    if (b == &g_stock) return 1;
    b->dead = true;
    if (!b->selected) release(b);
    return 1;
}

struct InfoHeader { uint32_t size; int32_t w, h; uint16_t planes, bits; uint32_t compression; };
void* CreateDIBSection(void*, const InfoHeader* info, uint32_t, void** pixels, void*, uint32_t) {
    constexpr int kMost = 8192;
    const int h = info ? (info->h < 0 ? -info->h : info->h) : 0;
    if (pixels) *pixels = nullptr;
    if (!info || !pixels || info->bits != 32 || info->w <= 0 || h <= 0 || info->w > kMost || h > kMost) return set_error(kErrBadParameter), nullptr;
    if (info->h > 0) {
        static bool told;
        if (!told) told = true, logf("[pe] mapa de bits de abajo arriba: se vera del reves");
    }
    Bitmap* const b = static_cast<Bitmap*>(malloc(sizeof(Bitmap)));
    uint32_t* const px = static_cast<uint32_t*>(calloc(static_cast<size_t>(info->w) * static_cast<size_t>(h), 4));
    if (!b || !px) {
        logf("[pe] sin memoria para una ventana de %dx%d", info->w, h);
        return free(b), free(px), set_error(kErrNoMemory), nullptr;
    }
    *b = {kBitmap, {px, info->w, h, info->w}, false, false};
    *pixels = px;
    return b;
}
int GdiFlush() { return 1; }

// Single-line ANSI title used by Bike Life. Provide bundled glyphs, with no Windows font catalogue.
void* CreateFontA(int height,int,int,int,int weight,uint32_t,uint32_t,uint32_t,uint32_t,uint32_t,uint32_t,uint32_t,uint32_t,const char*){
    if(height < -512 || height > 512)return nullptr;
    TitleFont* font=static_cast<TitleFont*>(malloc(sizeof(TitleFont)));
    if(font)*font={kFont,height<0?-height:height?height:16,weight,0,false};
    return font;
}
int EnumFontFamiliesExA(void*,void*,void*,intptr_t,uint32_t){return 0;}
uint32_t SetTextColor(void* p,uint32_t color){
    Dc* dc=as<Dc>(p,kDc);if(!dc)return 0xffffffffU;
    uint32_t old=dc->color;dc->color=color;return old;
}
int SetBkMode(void* p,int mode){
    Dc* dc=as<Dc>(p,kDc);if(!dc || (mode!=1 && mode!=2))return 0;
    int old=dc->background;dc->background=mode;return old;
}
struct TitleRect {int left,top,right,bottom;};
int DrawTextA(void* p,const char* str,int len,TitleRect* rect,uint32_t fmt){
    Dc* dc=as<Dc>(p,kDc); Bits data{};
    if(!dc || !str || !rect || !dc_bits(p,&data) || len < -1 || len>2048)return 0;
    if(len==-1) {len=0;while(len<2048 && str[len])++len;}
    if(!len)return 0;
    static bool fonts=false;
    if(!fonts){
        if(!web::font_add(400,vp_letters_400) || !web::font_add(700,vp_letters_700))return 0;
        fonts=true;
    }
    web::Style style;
    style.font=static_cast<float>(dc->font->size);
    style.weight=dc->font->weight>=600?700:400;
    float width=0;
    for(int i=0;i<len;i++)width+=web::char_width(static_cast<unsigned char>(str[i]),style);
    const float height=web::line_height(style);
    const float left=static_cast<float>(rect->left),top=static_cast<float>(rect->top);
    const float right=static_cast<float>(rect->right),bottom=static_cast<float>(rect->bottom);
    if(left < -65536 || top < -65536 || right>65536 || bottom>65536 || right<=left || bottom<=top)return 0;
    if(fmt & 0x400U) {rect->right=rect->left+static_cast<int>(width+.99f);rect->bottom=rect->top+static_cast<int>(height+.99f);return static_cast<int>(height);}
    float x=(fmt&1U)?(left+right-width)*.5f:(fmt&2U)?right-width:left;
    const float y=(fmt&4U)?(top+bottom-height)*.5f:(fmt&8U)?bottom-height:top;
    const int baseline=static_cast<int>(y+web::line_up(style)+.5f);
    web::fonts_trim();
    for(int i=0;i<len;i++){
        const auto c=static_cast<unsigned char>(str[i]);
        const auto* mask=web::glyph(c,style,1,1,x);
        if(mask)for(int j=0;j<mask->h;j++){
            int row=baseline+mask->y+j;
            if(row<0||row>=data.h||row<rect->top||row>=rect->bottom)continue;
            for(int k=0;k<mask->w;k++){
                int col=static_cast<int>(__builtin_floorf(x))+mask->x+k;
                if(col<0||col>=data.w||col<rect->left||col>=rect->right)continue;
                uint32_t a=mask->cover[static_cast<size_t>(j*mask->w+k)];
                if(!a)continue;
                uint32_t& pixel=data.px[row*data.stride+col];
                uint32_t result=0xff000000;
                for(unsigned shift=0;shift<=16;shift+=8) {
                    uint32_t fg=(dc->color>>(16-shift))&255U, bg=(pixel>>shift)&255U;
                    result|=((a*fg+(255U-a)*bg)/255U)<<shift;
                }
                pixel=result;
            }
        }
        x+=web::char_width(c,style);
    }
    return static_cast<int>(height+.5f);
}
int GetKeyNameTextA(uint32_t key,char* dst,int n){
    if(!dst || n<2)return 0;
    const unsigned scan=(key>>16)&255U;
    dst[0]=0;
    if(scan>=59 && scan<=68 && n>=(scan==68?4:3)){
        dst[0]='F';dst[1]=static_cast<char>('0'+(scan-58)%10);
        if(scan==68){dst[1]='1';dst[2]='0';dst[3]=0;return 3;}
        dst[2]=0;return 2;
    }
    if((scan==87 || scan==88) && n>=4){dst[0]='F';dst[1]='1';dst[2]=scan==87?'1':'2';dst[3]=0;return 3;}
    return 0;
}
const Row kRows[] = {
    VP_ROW(CreateFontA),VP_ROW(SetTextColor),VP_ROW(SetBkMode),VP_ROW(EnumFontFamiliesExA),VP_ROW(DrawTextA),VP_ROW(GetKeyNameTextA),
    VP_ROW(CreateCompatibleDC), VP_ROW(DeleteDC), VP_ROW(SelectObject), VP_ROW(DeleteObject), VP_ROW(CreateDIBSection), VP_ROW(GdiFlush),
};
const Table kTable = table_of(kRows);

}

const Table* gdi_table() { return &kTable; }

bool dc_bits(void* p, Bits* out) {
    const Dc* const dc = as<Dc>(p, kDc);
    if (!dc || !dc->bitmap->bits.px) return false;
    *out = dc->bitmap->bits;
    return true;
}

}
}
