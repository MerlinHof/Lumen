#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#define STBI_NO_HDR
#define STBI_NO_LINEAR
#define STBI_MAX_DIMENSIONS 256
#include "stb_image.h"

int map_decode_tile(const unsigned char *png,int size,unsigned char *gray) {
    int w,h,n;
    unsigned char *p=stbi_load_from_memory(png,size,&w,&h,&n,4);
    if(!p || w!=256 || h!=256){stbi_image_free(p);return 0;}
    for(int i=0;i<256*256;i++) {
        unsigned rgb=(p[4*i]*54u+p[4*i+1]*183u+p[4*i+2]*19u+128u)>>8;
        unsigned a=p[4*i+3];
        gray[i]=(unsigned char)((rgb*a+255u*(255u-a)+127u)/255u);
    }
    stbi_image_free(p);
    return 1;
}
