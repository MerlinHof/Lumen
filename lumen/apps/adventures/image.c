#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#define STBI_MAX_DIMENSIONS 2048
#include "stb_image.h"
#include <stddef.h>

int ink_image(const unsigned char *data,size_t size,unsigned char *pixels,int width,int height) {
    int w,h,n;
    if(!size || size>1024*1024 || !stbi_info_from_memory(data,(int)size,&w,&h,&n) ||
       w<=0 || h<=0 || (long long)w*h>2000000)return 0;
    unsigned char *image=stbi_load_from_memory(data,(int)size,&w,&h,&n,2);
    if(!image)return 0;
    int dw=width,dh=width*h/w;
    if(dh>height){dw=height*w/h;dh=height;}
    if(dw<1)dw=1;
    if(dh<1)dh=1;
    int x0=(width-dw)/2,y0=(height-dh)/2;
    for(int y=0;y<height;y++)for(int x=0;x<width;x++) {
        unsigned char gray=255;
        if(x>=x0 && x<x0+dw && y>=y0 && y<y0+dh) {
            int at=2*((y-y0)*h/dh*w+(x-x0)*w/dw);
            gray=(unsigned char)((image[at]*image[at+1]+255*(255-image[at+1])+127)/255);
        }
        pixels[y*width+x]=gray;
    }
    stbi_image_free(image);
    return 1;
}
