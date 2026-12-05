import pathlib, sys
source, destination, symbol = sys.argv[1:]
data = pathlib.Path(source).read_bytes()
pathlib.Path(destination).write_text('#pragma once\n#include <cstdint>\n#include <span>\ninline constexpr uint8_t '+symbol+'_base[] = {'+','.join(map(str,data))+'};\ninline constexpr std::span<const uint8_t> '+symbol+'{'+symbol+'_base};\n')
