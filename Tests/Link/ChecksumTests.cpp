#include "../../Link/Checksum.h"
#include <assert.h>
#include <stdio.h>
int main(){
    LinkCRC32 empty;assert(empty.value()==0);
    const char* s="123456789";LinkCRC32 whole;whole.update(s,9);assert(whole.value()==0xcbf43926u);
    LinkCRC32 parts;for(int i=0;i<9;++i)parts.update(s+i,1);assert(parts.value()==whole.value());
    puts("Link CRC32: empty, known vector and streamed chunks passed.");
}
