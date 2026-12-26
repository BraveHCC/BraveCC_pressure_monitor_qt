#!/bin/bash
set -e
cd "$(dirname "$0")"
qmake -o Makefile.auto AutomaticExporterIntegrationTest.pro
make -f Makefile.auto -j4
./automatic_exporter_integration_test
