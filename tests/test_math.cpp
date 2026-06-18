#include <cmath>

#include "og/math.hpp"
#include "test_framework.hpp"

using namespace og;

TEST_CASE("norm_cdf central values") {
    CHECK_CLOSE(math::norm_cdf(0.0), 0.5, 1e-15);
    CHECK_CLOSE(math::norm_cdf(1.0), 0.8413447460685429, 1e-12);
    CHECK_CLOSE(math::norm_cdf(-1.0), 0.15865525393145707, 1e-12);
    CHECK_CLOSE(math::norm_cdf(1.959963984540054), 0.975, 1e-12);
}

TEST_CASE("norm_cdf symmetry and monotonicity") {
    for (double x = -6.0; x <= 6.0; x += 0.25) {
        CHECK_CLOSE(math::norm_cdf(x) + math::norm_cdf(-x), 1.0, 1e-14);
    }
    CHECK(math::norm_cdf(0.5) > math::norm_cdf(0.4));
}

TEST_CASE("norm_cdf stays accurate in the deep tail") {
    // 1 - erf would round this to zero; erfc keeps it as a small positive value.
    double p = math::norm_cdf(-10.0);
    CHECK(p > 0.0);
    CHECK_CLOSE(p, 7.62e-24, 1e-26);
}

TEST_CASE("norm_pdf values") {
    CHECK_CLOSE(math::norm_pdf(0.0), 0.3989422804014327, 1e-15);
    CHECK_CLOSE(math::norm_pdf(1.0), math::norm_pdf(-1.0), 1e-15);
    CHECK_CLOSE(math::norm_pdf(2.0), 0.05399096651318806, 1e-15);
}

TEST_CASE("norm_inv_cdf inverts norm_cdf") {
    for (double x = -4.0; x <= 4.0; x += 0.5) {
        double p = math::norm_cdf(x);
        CHECK_CLOSE(math::norm_inv_cdf(p), x, 1e-9);
    }
    CHECK_CLOSE(math::norm_inv_cdf(0.975), 1.959963984540054, 1e-9);
    CHECK_CLOSE(math::norm_inv_cdf(0.5), 0.0, 1e-12);
}

TEST_CASE("norm_inv_cdf antithetic symmetry") {
    // Phi^-1(1-u) = -Phi^-1(u): the property that makes MC antithetic exact.
    for (double u = 0.01; u < 0.5; u += 0.05) {
        CHECK_CLOSE(math::norm_inv_cdf(1.0 - u), -math::norm_inv_cdf(u), 1e-9);
    }
}
