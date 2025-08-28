#include <iostream>
#include <fstream>
#include <unordered_map>
#include <vector>
#include <thread>
#include <mutex>
#include <queue>
#include <condition_variable>
#include <cctype>
#include <functional>
#include <sstream>
#include <algorithm>

class ThreadPool {
public:
    ThreadPool(size_t n) {
        for (size_t i = 0; i < n; i++) {
            workers.emplace_back([this] {
                while (true) {
                    std::function<void()> task;
                    {
                        std::unique_lock<std::mutex> lock(mtx);
                        cv.wait(lock, [this] { return !tasks.empty() || stop; });
                        if (stop && tasks.empty()) return;
                        task = std::move(tasks.front());
                        tasks.pop();
                    }
                    task();
                }
                });
        }
    }

    template <class F>
    void enqueue(F&& f) {
        {
            std::unique_lock<std::mutex> lock(mtx);
            tasks.emplace(std::forward<F>(f));
        }
        cv.notify_one();
    }

    void shutdown() {
        {
            std::unique_lock<std::mutex> lock(mtx);
            stop = true;
        }
        cv.notify_all();
        for (auto& t : workers) t.join();
    }

private:
    std::vector<std::thread> workers;
    std::queue<std::function<void()>> tasks;
    std::mutex mtx;
    std::condition_variable cv;
    bool stop = false;
};

// ---------------------------------------------------------
// Función para procesar un chunk y guardar posiciones y conteo en disco
void process_chunk_to_disk(const std::string& filename, size_t start, size_t size, const std::string& out_filename) {
    std::ifstream file(filename, std::ios::binary);
    if (!file.is_open()) {
        std::cerr << "No se pudo abrir el archivo chunk\n";
        return;
    }

    file.seekg(start);

    std::unordered_map<std::string, std::vector<size_t>> local_map;
    std::string word;
    char c;
    size_t pos = start;

    while (pos < start + size && file.get(c)) {
        if (std::isalnum((unsigned char)c)) {
            word.push_back(std::tolower(c));
        }
        else {
            if (!word.empty()) {
                local_map[word].push_back(pos - word.size());
                word.clear();
            }
        }
        pos++;
    }
    if (!word.empty()) {
        local_map[word].push_back(pos - word.size());
    }

    // Guardar resultados en archivo temporal con conteo
    std::ofstream out(out_filename);
    if (!out.is_open()) {
        std::cerr << "No se pudo abrir el archivo de salida: " << out_filename << "\n";
        return;
    }

    for (auto& kv : local_map) {
        const std::string& w = kv.first;
        const std::vector<size_t>& positions = kv.second;
        out << w << " " << positions.size(); // guardar conteo
        for (size_t p : positions) {
            out << " " << p;
        }
        out << "\n";
    }
}

void query_word(const std::string& word, size_t total_chunks) {
    size_t total_count = 0;
    std::vector<size_t> all_positions;

    for (size_t i = 0; i < total_chunks; i++) {
        std::ifstream in("Chunks/chunk_" + std::to_string(i) + ".txt");
        if (!in.is_open()) continue;

        std::string line;
        while (std::getline(in, line)) {
            std::istringstream ss(line);
            std::string w;
            size_t count;
            ss >> w >> count;
            if (w == word) {
                total_count += count;
                size_t pos;
                while (ss >> pos) {
                    all_positions.push_back(pos);
                }
            }
        }
    }

    std::cout << "Palabra '" << word << "' aparece " << total_count << " veces\n";
    std::cout << "Posiciones: ";
    for (size_t p : all_positions) std::cout << p << " ";
    std::cout << "\n";
}


int main() {
    size_t total_chunks = 0;
    std::string filename = "C:\\Users\\pacit\\Downloads\\bigdatatext\\wikipedia.txt";

    int option;
    std::cout << "Menu:\n";
    std::cout << "1. Hacer conteo de palabras\n";
    std::cout << "2. Solo consultar palabras (ya se hicieron los chunks)\n";
    std::cout << "Ingrese opción: ";
    std::cin >> option;

    if (option == 1) {
        std::ifstream file(filename, std::ios::binary | std::ios::ate);
        if (!file.is_open()) {
            std::cerr << "No se pudo abrir el archivo\n";
            return 1;
        }

        size_t filesize = file.tellg();
        size_t chunk_size = 50 * 1024 * 1024; // 200 MB

        size_t num_threads = std::thread::hardware_concurrency();

        ThreadPool pool(num_threads);

        size_t chunk_id = 0;
        for (size_t start = 0; start < filesize; start += chunk_size) {
            size_t size = std::min(chunk_size, filesize - start);
            std::string out_filename = "Chunks/chunk_" + std::to_string(chunk_id++) + ".txt";


            pool.enqueue([=] { process_chunk_to_disk(filename, start, size, out_filename); });
        }

        pool.shutdown();
        total_chunks = chunk_id;

        std::cout << "Chunks procesados y guardados en archivos temporales.\n";
        std::cout << "Cada línea tiene: palabra, conteo, posiciones...\n";

    } else if (option == 2) {
        std::cout << "Ingrese el número total de chunks que existen: ";
        std::cin >> total_chunks;
    } else {
        std::cout << "Opción no válida\n";
        return 0;
    }

    // Menú de consultas
    std::string query;
    while (true) {
        std::cout << "\nIngrese la palabra a consultar (o 'salir' para terminar): ";
        std::cin >> query;
        if (query == "salir") break;
        query_word(query, total_chunks);
    }

    std::cout << "Programa terminado.\n";
    return 0;
}

