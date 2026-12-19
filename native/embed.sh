set -eu
cat view.inc client.inc architecture.inc > simulation.js
for f in index.html traffic.js routing.js simulation.js; do
  printf 'static const char %s[]=R"NOCTOOL(' "$(echo "$f"|tr . _)"
  cat "$f"
  echo ')NOCTOOL";'
done > assets.hpp
g++ -I. -I../deps/nlohmann_json/include -std=c++17 -pthread -O2 -s -static main.cpp -o noc-tool
