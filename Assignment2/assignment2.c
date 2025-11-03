#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <sys/time.h>

#define min(a,b) ((a) < (b) ? (a) : (b))

typedef unsigned char BYTE;
typedef unsigned short WORD;
typedef unsigned int DWORD;
typedef unsigned int LONG;

struct tagBITMAPFILEHEADER
{
    WORD bfType; //specifies the file type
    DWORD bfSize; //specifies the size in bytes of the bitmap file
    WORD bfReserved1; //reserved; must be 0
    WORD bfReserved2; //reserved; must be 0
    DWORD bfOffBits; //species the offset in bytes from the bitmapfileheader to the bitmap bits
};

struct tagBITMAPINFOHEADER
{
    DWORD biSize; //specifies the number of bytes required by the struct
    LONG biWidth; //specifies width in pixels
    LONG biHeight; //specifies height in pixels
    WORD biPlanes; //specifies the number of color planes, must be 1;
    WORD biBitCount; //specifies the number of bit per pixel
    DWORD biCompression; //specifies the type of compression
    DWORD biSizeImage; //size of image in bytes
    LONG biXPelsPerMeter; //number of pixels per meter in x axis
    LONG biYPelsPerMeter; //number of pixels per meter in y axis
    DWORD biClrUsed; //number of colors used by the bitmap
    DWORD biClrImportant; //number of colors that are important
};

BYTE get_color(BYTE* imagedata, float x, float y, int imagewidth, int imageheight, int color){
    int x0 = floor(x);
    int x1 = min(x0 + 1, imagewidth - 1);
    int y0 = floor(y);
    int y1 = min(y0 + 1, imageheight - 1);

    float dx = x - x0;
    float dy = y - y0;

    int padding = (4 - (imagewidth * 3) % 4) % 4;
    int rowSize = imagewidth * 3 + padding;

    int index00 = y0 * rowSize + x0 * 3;
    int index10 = y0 * rowSize + x1 * 3;
    int index01 = y1 * rowSize + x0 * 3;
    int index11 = y1 * rowSize + x1 * 3;

    BYTE z00 = imagedata[index00 + color];
    BYTE z10 = imagedata[index10 + color];
    BYTE z01 = imagedata[index01 + color];
    BYTE z11 = imagedata[index11 + color];

    float z0 = z00 * (1 - dx) + z10 * dx;
    float z1 = z01 * (1 - dx) + z11 * dx;
    return (BYTE)(z0 * (1 - dy) + z1 * dy);
}

void print_manual(){
    printf("Expected Inputs:\n");
    printf("1\timagefile1\n");
    printf("2\timagefile2\n");
    printf("3\tratio\n");
    printf("4\tprocess#\n");
    printf("5\toutputfile\n");
}

int main(int argc, char *argv[]) {
    
    if(argc != 6){
        print_manual();
        return 0;
    }

    char *input1 = argv[1];
    char *input2 = argv[2];
    char *output = argv[5];

    char *endptr;
    float ratio = strtof(argv[3], &endptr);
    if(*endptr != '\0' || ratio < 0.0f || ratio > 1.0f){
        print_manual();
        return 0;
    }
    int processes = strtol(argv[4], &endptr, 10);
    if(*endptr != '\0' || processes < 1 || processes > 4){
        print_manual();
        return 0;
    }

    if(!input1 || !input2 || !ratio || !processes || !output){
        print_manual();
        return 0;
    }

    FILE *inf1 = fopen(input1, "rb");
    FILE *inf2 = fopen(input2, "rb");

    if(!inf1 || !inf2){
        print_manual();
        return 0;
    }

    struct tagBITMAPFILEHEADER fileHeader1;
    struct tagBITMAPINFOHEADER infoHeader1;
    struct tagBITMAPFILEHEADER fileHeader2;
    struct tagBITMAPINFOHEADER infoHeader2;
    struct tagBITMAPFILEHEADER fileHeaderResult;
    struct tagBITMAPINFOHEADER infoHeaderResult;
    
    fread(&fileHeader1.bfType, 2, 1, inf1);
    fread(&fileHeader1.bfSize, 4, 1, inf1);
    fread(&fileHeader1.bfReserved1, 2, 1, inf1);
    fread(&fileHeader1.bfReserved2, 2, 1, inf1);
    fread(&fileHeader1.bfOffBits, 4, 1, inf1);
    fread(&infoHeader1, sizeof(infoHeader1), 1, inf1);

    fread(&fileHeader2.bfType, 2, 1, inf2);
    fread(&fileHeader2.bfSize, 4, 1, inf2);
    fread(&fileHeader2.bfReserved1, 2, 1, inf2);
    fread(&fileHeader2.bfReserved2, 2, 1, inf2);
    fread(&fileHeader2.bfOffBits, 4, 1, inf2);
    fread(&infoHeader2, sizeof(infoHeader2), 1, inf2);

    BYTE *data1 = (BYTE*)mmap(NULL, infoHeader1.biSizeImage, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    BYTE *data2 = (BYTE*)mmap(NULL, infoHeader2.biSizeImage, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);

    fileHeaderResult = fileHeader1.bfSize >= fileHeader2.bfSize ? fileHeader1 : fileHeader2;
    infoHeaderResult = infoHeader1.biSizeImage >= infoHeader2.biSizeImage ? infoHeader1 : infoHeader2;
    
    BYTE *result = (BYTE*)mmap(NULL, infoHeaderResult.biSizeImage, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    
    fread(data1, infoHeader1.biSizeImage, 1, inf1);
    fread(data2, infoHeader2.biSizeImage, 1, inf2);

    fclose(inf1);
    fclose(inf2);

    int padding = (4 - (infoHeaderResult.biWidth * 3) % 4) % 4;
    int rowSize = infoHeaderResult.biWidth * 3 + padding;

    int chunkSize1 = (int)round(infoHeader1.biHeight / processes);
    int chunkSize2 = (int)round(infoHeader2.biHeight / processes);
    int chunkSizeLarge = (chunkSize1 > chunkSize2) ? chunkSize1 : chunkSize2;

    struct timeval start, end;
    gettimeofday(&start, NULL);

    for(int i = 0; i < processes; i++){
        if(fork() == 0){
            
            for(int y = i * chunkSizeLarge; y < (i+1) * chunkSizeLarge; y++){
                for (int x = 0; x < infoHeaderResult.biWidth; x++) {
                    int widthResult = infoHeaderResult.biWidth;
                    int heightResult = infoHeaderResult.biHeight;

                    int width1 = infoHeader1.biWidth;
                    int height1 = infoHeader1.biHeight;

                    int width2 = infoHeader2.biWidth;
                    int height2 = infoHeader2.biHeight;
                    
                    int index = y * rowSize + x * 3;

                    float x_1 = x * (float)width1 / widthResult;
                    float y_1 = y * (float)height1 / heightResult;
                    float x_2 = x * (float)width2 / widthResult;
                    float y_2 = y * (float)height2 / heightResult;

                    BYTE red1 = get_color(data1, x_1, y_1, width1, height1, 2);
                    BYTE red2 = get_color(data2, x_2, y_2, width2, height2, 2);
                    BYTE green1 = get_color(data1, x_1, y_1, width1, height1, 1);
                    BYTE green2 = get_color(data2, x_2, y_2, width2, height2, 1);
                    BYTE blue1 = get_color(data1, x_1, y_1, width1, height1, 0);
                    BYTE blue2 = get_color(data2, x_2, y_2, width2, height2, 0);

                    result[index + 2] = (BYTE)(ratio * red1 + (1-ratio) * red2); // Red
                    result[index + 1] = (BYTE)(ratio * green1 + (1-ratio) * green2); // Green
                    result[index + 0] = (BYTE)(ratio * blue1 + (1-ratio) * blue2); // Blue
                }
            }
            return 0;
        }
    }

    for(int i = 0; i < processes; i++) wait(0);

    gettimeofday(&end, NULL);  // End timer

    long seconds = end.tv_sec - start.tv_sec;
    long microseconds = end.tv_usec - start.tv_usec;
    double time = (seconds*1000000) + microseconds;

    printf("%.6f\n", time);

    FILE *outf = fopen(output, "wb");

    fwrite(&fileHeaderResult.bfType, 2, 1, outf);
    fwrite(&fileHeaderResult.bfSize, 4, 1, outf);
    fwrite(&fileHeaderResult.bfReserved1, 2, 1, outf);
    fwrite(&fileHeaderResult.bfReserved2, 2, 1, outf);
    fwrite(&fileHeaderResult.bfOffBits, 4, 1, outf);
    fwrite(&infoHeaderResult, sizeof(infoHeaderResult), 1, outf);
    fwrite(result, infoHeaderResult.biSizeImage, 1, outf);

    fclose(outf);

    munmap(data1, infoHeader1.biSizeImage);
    munmap(data2, infoHeader2.biSizeImage);
    munmap(result, infoHeaderResult.biSizeImage);
}