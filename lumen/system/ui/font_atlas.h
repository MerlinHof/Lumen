/* Bit-exact bounded UI glyph cache. Each packet has a 1..64 byte length;
 * high bits select literal antialias bytes, black or white. No per-glyph heap
 * allocation and no image decoding or extra filesystem work on the tap path. */
enum { PACKED_GLYPH_SLOTS=32, PACKED_GLYPH_MAX=2700 };
static const unsigned char *packed_glyph_pixels(const Font *font,unsigned code) {
    static struct {
        const Font *font;
        unsigned code;
        unsigned char pixels[PACKED_GLYPH_MAX];
    } slots[PACKED_GLYPH_SLOTS];
    unsigned slot=((code^(code>>5))*17+font->face*7)&(PACKED_GLYPH_SLOTS-1);
    if(slots[slot].font==font && slots[slot].code==code)return slots[slot].pixels;
    unsigned char *pixel=slots[slot].pixels;
    unsigned char *write=pixel,*end=pixel+font->w*font->h;
    const unsigned char *read=font->pixels+font->offset[code];
    const unsigned char *after=font->pixels+font->offset[code+1];
    while(read<after && write<end) {
        unsigned token=*read++,count=(token&63)+1,type=token>>6;
        if(count>(unsigned)(end-write) || type==3)break;
        if(type)memset(write,type==2 ? 255 : 0,count);
        else {
            if(count>(unsigned)(after-read))break;
            memcpy(write,read,count);
            read+=count;
        }
        write+=count;
    }
    if(write!=end || read!=after)memset(pixel,255,(size_t)(end-pixel));
    slots[slot].font=font;
    slots[slot].code=code;
    return pixel;
}
