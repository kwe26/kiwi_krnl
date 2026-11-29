/*
 * cxxdemo - a tour of C++ on Kiwi: classes and virtual functions, templates,
 * lambdas, the containers in include/c++, smart pointers, string streams,
 * static constructors/destructors and the Kiwi C API from C++.
 *
 * Built on the host by g++ (see docs/cpp.md); run it with: cxxdemo
 */
#include <iostream>
#include <iomanip>
#include <sstream>
#include <string>
#include <vector>
#include <map>
#include <unordered_map>
#include <memory>
#include <functional>
#include <algorithm>
#include <numeric>
#include <array>
#include <cmath>
#include <kiwi/kiwi.h>

namespace {

struct Shape {
    virtual ~Shape() = default;
    virtual double area() const = 0;
    virtual std::string name() const = 0;
};

struct Circle : Shape {
    double r;
    explicit Circle(double radius) : r(radius) {}
    double area() const override { return M_PI * r * r; }
    std::string name() const override { return "circle"; }
};

struct Rect : Shape {
    double w, h;
    Rect(double width, double height) : w(width), h(height) {}
    double area() const override { return w * h; }
    std::string name() const override { return "rect"; }
};

template <class T> T sum_squares(const std::vector<T> &v)
{
    return std::accumulate(v.begin(), v.end(), T{}, [](T acc, T x) { return acc + x * x; });
}

/* runs before main() and after it returns */
struct Banner {
    Banner() { std::cout << "[static constructor ran]\n"; }
    ~Banner() { std::cout << "[static destructor ran]" << std::endl; }
} banner;

}  // namespace

int main(int argc, char **argv)
{
    std::cout << "C++ on Kiwi " << KIWI_RELEASE << " (g++ " << __GNUC__ << '.' << __GNUC_MINOR__
              << ", C++" << __cplusplus / 100 % 100 << ")\n\n";

    std::vector<std::unique_ptr<Shape>> shapes;
    shapes.push_back(std::make_unique<Circle>(1.5));
    shapes.push_back(std::make_unique<Rect>(3, 4));
    shapes.push_back(std::make_unique<Circle>(0.5));
    std::sort(shapes.begin(), shapes.end(),
              [](const auto &a, const auto &b) { return a->area() < b->area(); });
    std::cout << "shapes by area:\n";
    for (const auto &s : shapes)
        std::cout << "  " << std::setw(7) << std::left << s->name() << std::right
                  << std::fixed << std::setprecision(3) << s->area() << '\n';

    std::vector<int> v(10);
    std::iota(v.begin(), v.end(), 1);
    std::cout << std::defaultfloat << "\nsum of squares 1..10 = " << sum_squares(v) << '\n';
    v.erase(std::remove_if(v.begin(), v.end(), [](int x) { return x % 3 == 0; }), v.end());
    std::cout << "without multiples of 3:";
    for (int x : v)
        std::cout << ' ' << x;
    std::cout << '\n';

    std::map<std::string, int> words;
    std::istringstream text("the quick brown fox jumps over the lazy dog the end");
    for (std::string w; text >> w;)
        words[w]++;
    std::cout << "\nword counts (sorted):";
    for (const auto &[word, n] : words)
        std::cout << ' ' << word << '=' << n;
    std::cout << '\n';

    std::unordered_map<std::string, std::function<double(double)>> ops = {
        { "sqrt", [](double x) { return std::sqrt(x); } },
        { "square", [](double x) { return x * x; } },
        { "half", [](double x) { return x / 2; } },
    };
    std::cout << "ops on 16: sqrt=" << ops["sqrt"](16) << " square=" << ops["square"](16)
              << " half=" << ops["half"](16) << '\n';

    auto shared = std::make_shared<std::string>("shared text");
    auto copy = shared;
    std::cout << "shared_ptr use_count = " << shared.use_count() << " (\"" << *copy << "\")\n";

    std::array<int, 5> a{ 5, 3, 9, 1, 7 };
    std::sort(a.begin(), a.end());
    std::ostringstream out;
    out << "sorted array: " << a[0] << ' ' << a[1] << ' ' << a[2] << ' ' << a[3] << ' ' << a[4];
    std::cout << out.str() << "  max=" << *std::max_element(a.begin(), a.end())
              << "  hex(255)=" << std::hex << 255 << std::dec << '\n';

    struct kiwi_kzstat z;
    if (kz_stat(&z) == 0)
        std::cout << "\nfrom the kernel: " << z.total_frames / 256 << " MB RAM, "
                  << z.z_pages << " pages compressed into " << z.z_bytes / 1024 << " KB\n";

    if (argc > 1) {
        std::cout << "arguments:";
        for (int i = 1; i < argc; i++)
            std::cout << " [" << argv[i] << ']';
        std::cout << '\n';
    }
    return 0;
}
