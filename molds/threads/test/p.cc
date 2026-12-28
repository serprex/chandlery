#include <thread>
#include <vector>
#include <iostream>
#include <mutex>
#include <condition_variable>
int main() { std::mutex m; std::condition_variable cv; int turn = 0; std::vector<std::thread> v;
	for (int i = 0; i < 4; i++) v.emplace_back([&, i] { for (int k = 0; k < 2000; k++) { std::unique_lock l(m); cv.wait(l, [&] { return turn % 4 == i; }); turn++; cv.notify_all(); } });
	for (auto &t : v) t.join(); std::cout << "turns " << turn << "\n"; }
