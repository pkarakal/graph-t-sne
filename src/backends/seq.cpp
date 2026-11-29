// seq.cpp -- the tsne_seq program; the backend is in seq.hpp.
#include "backends/seq.hpp"

int main(int argc, char **argv) { return tsne::run<tsne::Sequential>(argc, argv); }
