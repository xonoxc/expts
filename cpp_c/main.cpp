#include <iostream>
#include <optional>
#include <vector>
#include <utility>
#include <print>


template<typename T , typename V>
class Dictionary  {
private:
	std::vector<std::pair<T,V>> container;
	std::size_t max;
	std::size_t insertions;
	std::size_t insert_inspections;
	std::size_t lookup_inspections;


public:
	Dictionary(std::size_t cap) : max(cap), insertions(0), insert_inspections(0), lookup_inspections(0) {
		if(cap == 0) 
			throw std::invalid_argument("capacity can't be 0");
		container.reserve(cap);
	}

	bool set(const T& key , const V& val) {
		for (auto & elem : container) {
			insert_inspections++;

			if (key == elem.first) {
				elem.second= val;
				return true;
			}
		}

		if (container.size() >= max) return false;

		std::pair ent = {key, val};

		container.push_back(ent);
		insertions++;

		return true;
	}

	std::optional<V> get(const T& key) {
		for (const auto& elem :  container) {
			lookup_inspections++;
			if (elem.first == key) 
				return elem.second;
		}
		return std::nullopt;
	}


	void info() {
		std::printf("\n");
		std::printf("STATS:\n");
		std::printf("insertions ::{%zu} \n" , insertions);
		std::printf("insert_inspections ::{%zu} \n" , insert_inspections);
		std::printf("lookup_inspections ::{%zu} \n" , lookup_inspections);
	}

};


int main() {
	Dictionary<int , std::string> *dict  
		= new Dictionary<int, std::string>(10);


	for (int i = 1; i <= 10; i++) 
		dict->set(i, "value");

	dict->get(1);
	dict->get(10);
	dict->get(99);

	dict->info();

	delete dict;
	dict = nullptr;

	return 0;

}
