#ifndef _Img3Defs_h
#define _Img3Defs_h

// +@external_Src(https://theapplewiki.com/wiki/IMG3_File_Format)
typedef struct img3File {
    uint32_t magic;       // ASCII_LE("Img3")
    uint32_t fullSize;    // full size of fw image
    uint32_t sizeNoPack;  // size of fw image without header
    uint32_t sigCheckArea;// although that is just my name for it, this is the
                          // size of the start of the data section (the code) up to
                          // the start of the RSA signature (SHSH section)
    uint32_t ident;       // identifier of image, used when bootrom is parsing images
                          // list to find LLB (illb), LLB parsing it to find iBoot (ibot),
                          // etc. 
    img3Tag  tags[];      // continues until end of file
};

typedef struct img3Tag {
    uint32_t magic;            // see below
    uint32_t totalLength;      // length of tag including "magic" and these two length values
    uint32_t dataLength;       // length of tag data
    uint8_t  data[dataLength];
    uint8_t  pad[totalLength - dataLength - 12]; // Typically padded to 4 byte multiple
};

// +@external_Src(https://theapplewiki.com/index.php?title=KBAG&wprov=rarw1)
typedef struct Unparsed_KBAG {
     uint32_t magic;       // string with bytes flipped. "KBAG" in little-endian.
     uint32_t fullSize;    // size of KBAG, its contents, and it's padding.
     uint32_t tagDataSize; // size of KBAG without this (0xC byte sized) header.
     uint32_t cryptState;  // 1 if the key and IV in the KBAG are encrypted with the production GID Key.
                           // 2 if the key and IV are encrypted with the development GID Key, used when the processor is demoted.
     uint32_t aesType;     // 0x80 = AES128 / 0xC0 = AES192 / 0x100 = AES256
     uint8_t encIV[16];    // IV for the firmware file, encrypted with the GID Key.
     uint8_t encKey[0];    // Key for the firmware file, encrypted with the GID Key. Size determined by aesType/8.
} UnparsedKbag_t;

// -@end_external_Src 

typedef struct KernelImg3 {
    uint32_t magic;
    uint32_t totalLength;
    img3Tag tags[];
};

#endif