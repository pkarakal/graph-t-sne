// pthreads.cpp -- the tsne_pthreads program; the backend is in pthreads.hpp.
#include "backends/pthreads.hpp"

int main(int argc, char **argv) { return tsne::run<tsne::Pthreads>(argc, argv); }
