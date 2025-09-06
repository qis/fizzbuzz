#include <pthread.h>

class fizzbuzz_printer {
public:
  static constexpr std::uint32_t fizz{0x7A7A6946};               // "Fizz"
  static constexpr std::uint32_t buzz{0x7A7A7542};               // "Buzz"
  static constexpr std::uint64_t fizzbuzz{0x7A7A7542'7A7A6946};  // "FizzBuzz"

  fizzbuzz_printer(std::size_t numbers, std::size_t threads, std::size_t buffer_size) :
    numbers_{numbers}, outputs_{threads > 1 ? threads - 1 : 1} {
    // Calculate how long each record can be.
    const auto number_size = std::format("{}\n", numbers).size();
    const auto insert_size = std::string_view{"FizzBuzz\n"}.size();
    const auto record_size = std::max(number_size, insert_size);

    // Calculate how many buffers we need.
    const auto records = buffer_size * 1'024 / record_size;
    required_buffers_ = numbers / records + 1;

    threads_.reserve(outputs_.size());
    for (std::size_t i = 0; i < outputs_.size(); i++)
      threads_.emplace_back(&fizzbuzz_printer::producer, this, i, record_size, buffer_size * 1'024);
  }

  fizzbuzz_printer(fizzbuzz_printer&& other) = delete;
  fizzbuzz_printer(const fizzbuzz_printer& other) = delete;
  fizzbuzz_printer& operator=(fizzbuzz_printer&& other) = delete;
  fizzbuzz_printer& operator=(const fizzbuzz_printer& other) = delete;

  ~fizzbuzz_printer() {
    for (auto& thread : threads_)
      thread.join();
    for (auto& output : outputs_) {
      std::free(output[0].data);
      std::free(output[1].data);
    }
  }

  void print() {
    set_affinity(0);
    const auto outputs_size = outputs_.size();
    for (std::size_t i = 0; i < required_buffers_; i++) {
      const auto output_index = i % outputs_size;
      const auto buffer_index = i / outputs_size % 2;
      auto& buffer = outputs_[output_index][buffer_index];
      std::size_t size = 0;
      do {
        buffer.size.wait(0, std::memory_order_acquire);
        size = buffer.size.load(std::memory_order_relaxed);
      } while (!size);
      std::fwrite(buffer.data, sizeof(char), size, stdout);
      buffer.size.store(0, std::memory_order_release);
      buffer.size.notify_one();
    }
    std::fflush(stdout);
  }

private:
  struct output {
    char* data{nullptr};
    std::atomic_size_t size{0};
  };

  void producer(std::size_t thread, std::size_t record_size, std::size_t buffer_size) {
    set_affinity(thread + 1);
    auto& output = outputs_[thread];
    output[0].data = static_cast<char*>(std::malloc(buffer_size));
    output[1].data = static_cast<char*>(std::malloc(buffer_size));
    const auto end = numbers_ + 1;
    const auto outputs_size = outputs_.size();
    const auto records = buffer_size / record_size;
    std::size_t record = records * thread + 1;
    for (std::size_t i = thread, buffer_index = 0; i < required_buffers_; i += outputs_size) {
      auto& buffer = output[buffer_index++ % 2];
      for (auto size = buffer.size.load(std::memory_order_acquire); size;) {
        buffer.size.wait(size, std::memory_order_acquire);
        size = buffer.size.load(std::memory_order_relaxed);
      }
      auto out = buffer.data;
      for (auto j = record, max = std::min(end, record + records); j < max; j++) {
        if (j % 3 == 0) {
          if (j % 5 == 0) {
            *reinterpret_cast<std::uint64_t*>(out) = fizzbuzz;
            out += 8;
          } else {
            *reinterpret_cast<std::uint32_t*>(out) = fizz;
            out += 4;
          }
        } else if (j % 5 == 0) {
          *reinterpret_cast<std::uint32_t*>(out) = buzz;
          out += 4;
        } else {
          out = std::to_chars(out, out + record_size, j).ptr;
        }
        *out++ = '\n';
      }
      buffer.size.store(out - buffer.data, std::memory_order_release);
      buffer.size.notify_one();
      record += records * outputs_size * 2;
    }
  }

  bool set_affinity(std::size_t cpu) {
    cpu_set_t cpu_set;
    CPU_ZERO(&cpu_set);
    CPU_SET(cpu, &cpu_set);
    return pthread_setaffinity_np(pthread_self(), sizeof(cpu_set), &cpu_set) == 0;
  }

  const std::size_t numbers_;
  std::vector<std::array<output, 2>> outputs_;
  std::vector<std::jthread> threads_;
  std::size_t required_buffers_{0};
};

int main(int argc, char* argv[]) {
  try {
    using clock = std::chrono::steady_clock;
    using std::chrono::duration_cast;
    using std::chrono::milliseconds;
    const clock::time_point start = clock::now();
    const std::size_t threads = std::thread::hardware_concurrency();
    const std::size_t numbers = argc > 1 ? std::stoull(argv[1]) : 1'000'000'000;
    const std::size_t bufsize = argc > 2 ? std::stoull(argv[2]) : std::max(1uz, numbers / 1'000);
    std::array<clock::time_point, 2> tp;
    {
      fizzbuzz_printer printer{numbers, threads, bufsize};
      tp[0] = clock::now();
      printer.print();
      tp[1] = clock::now();
    }
    const auto final = clock::now();
    std::println(stderr, "threads     : {}", threads);
    std::println(stderr, "buffers     : {} KiB", threads * 2 * bufsize);
    std::println(stderr, "numbers     : {}", numbers);
    std::println(stderr, "preparation : {} ms", duration_cast<milliseconds>(tp[0] - start).count());
    std::println(stderr, "execution   : {} ms", duration_cast<milliseconds>(tp[1] - tp[0]).count());
    std::println(stderr, "shutdown    : {} ms", duration_cast<milliseconds>(final - tp[1]).count());
  }
  catch (const std::exception& e) {
    std::cerr << "Error: " << e.what() << '\n';
    return EXIT_FAILURE;
  }
  return EXIT_SUCCESS;
}
