#include "guance_qt.hpp"

#include <QCoreApplication>

#include <cassert>

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    auto& sdk = guance::qt::Sdk::instance();
    assert(!sdk.version().isEmpty());
    assert(!sdk.isActive());
    assert(!sdk.attach(nullptr));
    return 0;
}
