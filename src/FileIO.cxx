#include "FileIO.hxx"
#include "MTD.hxx"
#include "MTDdecl.hxx"
#include "MTDStore.hxx"
#include "globals.hxx"

int load_mtd(char* filename) {
    MTDStore store;
    return store.Load(*mtd, filename);
}

int save_mtd(char* filename) {
    MTDStore store;
    return store.Save(*mtd, filename);
}
