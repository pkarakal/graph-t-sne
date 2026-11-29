// openmp.cpp -- the tsne_openmp program; the backend is in openmp.hpp.
#include "backends/openmp.hpp"

int main(int argc, char **argv) { return tsne::run<tsne::OpenMP>(argc, argv); }
