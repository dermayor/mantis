## ⚙️ Building & Installing

```bash
cmake -B build -S . -DCMAKE_BUILD_TYPE=Release
sudo cmake --build build --target install -- -j$(nproc)
```