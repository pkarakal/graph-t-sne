// io.cpp -- see io.hpp.
#include "core/io.hpp"

#include <hdf5.h>

#include <array>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <limits>
#include <stdexcept>
#include <utility>

namespace tsne::io {
    namespace {
        [[noreturn]] void fail(const std::string &what) { throw std::runtime_error(what); }

        // RAII for HDF5 identifiers.
        class Hid {
        public:
            using Closer = herr_t (*)(hid_t);

            Hid(hid_t id, Closer close) : id_(id), close_(close) {
            }

            Hid(const Hid &) = delete;

            Hid &operator=(const Hid &) = delete;

            Hid(Hid &&o) noexcept : id_(std::exchange(o.id_, H5I_INVALID_HID)), close_(o.close_) {
            }

            ~Hid() {
                if (id_ >= 0) close_(id_);
            }

            operator hid_t() const { return id_; } // NOLINT: implicit by design
            [[nodiscard]] bool valid() const { return id_ >= 0; }

        private:
            hid_t id_;
            Closer close_;
        };

        Hid open_file(const std::string &path) {
            Hid f(H5Fopen(path.c_str(), H5F_ACC_RDONLY, H5P_DEFAULT), H5Fclose);
            if (!f.valid()) fail("cannot open " + path);
            return f;
        }

        std::vector<hsize_t> dims_of(hid_t dset) {
            Hid space(H5Dget_space(dset), H5Sclose);
            int rank = H5Sget_simple_extent_ndims(space);
            std::vector<hsize_t> d(static_cast<std::size_t>(rank));
            H5Sget_simple_extent_dims(space, d.data(), nullptr);
            return d;
        }

        // Read a whole dataset converting to the memory type of T (HDF5 converts
        // u64 -> i32 etc. on the fly, with range checks).
        template<class T>
        std::vector<T> read_dataset(hid_t file, const char *name, hid_t memtype) {
            if (H5Lexists(file, name, H5P_DEFAULT) <= 0) fail(std::string("missing dataset ") + name);
            Hid d(H5Dopen2(file, name, H5P_DEFAULT), H5Dclose);
            if (!d.valid()) fail(std::string("cannot open dataset ") + name);
            hsize_t count = 1;
            for (hsize_t x: dims_of(d)) count *= x;
            std::vector<T> out(count);
            if (count > 0 && H5Dread(d, memtype, H5S_ALL, H5S_ALL, H5P_DEFAULT, out.data()) < 0)
                fail(std::string("cannot read dataset ") + name);
            return out;
        }

        std::vector<double> read_doubles(hid_t f, const char *name) {
            return read_dataset<double>(f, name, H5T_NATIVE_DOUBLE);
        }

        double read_scalar(hid_t f, const char *name) {
            auto v = read_doubles(f, name);
            if (v.empty()) fail(std::string("empty dataset ") + name);
            return v[0];
        }

        // --- writing -------------------------------------------------------------

        void set_string_attr(hid_t obj, const char *name, const std::string &value) {
            Hid type(H5Tcopy(H5T_C_S1), H5Tclose);
            H5Tset_size(type, std::max<std::size_t>(value.size(), 1));
            H5Tset_strpad(type, H5T_STR_NULLTERM);
            Hid space(H5Screate(H5S_SCALAR), H5Sclose);
            Hid attr(H5Acreate2(obj, name, type, space, H5P_DEFAULT, H5P_DEFAULT), H5Aclose);
            H5Awrite(attr, type, value.c_str());
        }

        // dims as HDF5 sees them (row major). A MATLAB 2 x n matrix is HDF5 (n, 2).
        void write_doubles(hid_t file, const char *name, const double *data,
                           std::vector<hsize_t> dims) {
            Hid space(H5Screate_simple(static_cast<int>(dims.size()), dims.data(), nullptr), H5Sclose);
            Hid dcpl(H5Pcreate(H5P_DATASET_CREATE), H5Pclose);
            hsize_t total = 1;
            for (auto d: dims) total *= d;
            if (total >= 4096 && H5Zfilter_avail(H5Z_FILTER_DEFLATE) > 0) {
                std::vector<hsize_t> chunk = dims;
                chunk[0] = std::min<hsize_t>(dims[0], 1 << 16);
                H5Pset_chunk(dcpl, static_cast<int>(chunk.size()), chunk.data());
                H5Pset_shuffle(dcpl);
                H5Pset_deflate(dcpl, 4);
            }
            Hid d(H5Dcreate2(file, name, H5T_IEEE_F64LE, space, H5P_DEFAULT, dcpl, H5P_DEFAULT),
                  H5Dclose);
            if (!d.valid()) fail(std::string("cannot create dataset ") + name);
            if (H5Dwrite(d, H5T_NATIVE_DOUBLE, H5S_ALL, H5S_ALL, H5P_DEFAULT, data) < 0)
                fail(std::string("cannot write dataset ") + name);
            set_string_attr(d, "MATLAB_class", "double");
        }

        // The 128-byte MAT v7.3 header in the HDF5 user block: 116 bytes of text,
        // 8 bytes of subsystem offset, version 0x0200, and the endian marker "IM".
        void write_mat_header(const std::string &path) {
            std::array<char, 128> h{};
            std::memset(h.data(), ' ', 116);
            std::time_t now = std::time(nullptr);
            char when[64];
            std::strftime(when, sizeof when, "%a %b %d %H:%M:%S %Y", std::localtime(&now));
            int len = std::snprintf(h.data(), 116,
                                    "MATLAB 7.3 MAT-file, Platform: GLNXA64, Created on: %s HDF5 schema 1.00 .",
                                    when);
            if (len >= 0 && len < 116) h[static_cast<std::size_t>(len)] = ' ';
            h[124] = 0x00;
            h[125] = 0x02;
            h[126] = 'I';
            h[127] = 'M';
            std::FILE *f = std::fopen(path.c_str(), "r+b");
            if (!f) fail("cannot reopen " + path);
            std::fwrite(h.data(), 1, h.size(), f);
            std::fclose(f);
        }
    } // namespace

    Graph read_graph(const std::string &base) {
        const std::string path = base + ".mat";
        Hid f = open_file(path);
        Graph g;
        auto jc = read_dataset<offset_t>(f, "/A/jc", H5T_NATIVE_INT64);
        if (jc.size() < 2) fail(path + ": empty matrix");
        const auto n64 = static_cast<std::int64_t>(jc.size() - 1);
        if (n64 > std::numeric_limits<index_t>::max()) fail(path + ": too many nodes");
        g.W.n = static_cast<index_t>(n64);
        g.W.rowptr = std::move(jc);
        g.W.col = read_dataset<index_t>(f, "/A/ir", H5T_NATIVE_INT32);
        g.W.val = read_doubles(f, "/A/data");
        if (static_cast<offset_t>(g.W.col.size()) != g.W.nnz() ||
            static_cast<offset_t>(g.W.val.size()) != g.W.nnz())
            fail(path + ": inconsistent sparse matrix");
        if (H5Lexists(f, "/label", H5P_DEFAULT) > 0)
            g.label = read_dataset<std::int64_t>(f, "/label", H5T_NATIVE_INT64);
        else
            g.label.assign(static_cast<std::size_t>(g.W.n), 0);
        return g;
    }

    State read_state(const std::string &base) {
        const std::string path = base + "-Y0.mat";
        Hid f = open_file(path);
        State s;
        s.Y = read_doubles(f, "/Y0");
        if (s.Y.size() % 2 != 0) fail(path + ": Y0 is not 2 x n");
        s.n = static_cast<index_t>(s.Y.size() / 2);
        s.u = read_scalar(f, "/u");
        s.theta = read_scalar(f, "/theta");
        return s;
    }

    bool reference_exists(const std::string &base) {
        return std::filesystem::exists(base + "-ref.mat");
    }

    Reference read_reference(const std::string &base) {
        const std::string path = base + "-ref.mat";
        Hid f = open_file(path);
        Reference r;
        r.beta = read_doubles(f, "/beta");
        r.Fattr = read_doubles(f, "/Fattr");
        r.Frep = read_doubles(f, "/Frep");
        r.Z = read_scalar(f, "/Z");
        r.n = static_cast<index_t>(r.beta.size());
        return r;
    }

    void write_results(const std::string &path, const Results &r,
                       const std::map<std::string, std::string> &meta) {
        if (auto dir = std::filesystem::path(path).parent_path(); !dir.empty())
            std::filesystem::create_directories(dir);
        Hid fcpl(H5Pcreate(H5P_FILE_CREATE), H5Pclose);
        H5Pset_userblock(fcpl, 512);
        {
            Hid f(H5Fcreate(path.c_str(), H5F_ACC_TRUNC, fcpl, H5P_DEFAULT), H5Fclose);
            if (!f.valid()) fail("cannot create " + path);
            const auto n = static_cast<hsize_t>(r.beta.size());
            write_doubles(f, "/beta", r.beta.data(), {n});
            write_doubles(f, "/Fattr", r.Fattr.data(), {n, 2});
            write_doubles(f, "/Frep", r.Frep.data(), {n, 2});
            write_doubles(f, "/grad", r.grad.data(), {n, 2});
            write_doubles(f, "/Z", &r.Z, {1});
            Hid root(H5Gopen2(f, "/", H5P_DEFAULT), H5Gclose);
            for (const auto &[k, v]: meta) set_string_attr(root, k.c_str(), v);
        }
        write_mat_header(path);
    }

    Results read_results(const std::string &path) {
        Hid f = open_file(path);
        Results r;
        r.beta = read_doubles(f, "/beta");
        r.Fattr = read_doubles(f, "/Fattr");
        r.Frep = read_doubles(f, "/Frep");
        r.grad = read_doubles(f, "/grad");
        r.Z = read_scalar(f, "/Z");
        return r;
    }
} // namespace tsne::io
