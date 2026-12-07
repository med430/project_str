CC      = gcc
CFLAGS  = -Wall -Wextra -O2 -Iinclude -pthread
LDFLAGS = -pthread -lm

LIB  = build/librtair.a
OBJ  = build/rt_log.o build/rt_msg.o build/rt_bus.o build/rt_task.o build/rt_resource.o \
       build/rt_sched.o build/rt_sync.o build/rt_entity.o build/rt_table.o
BINS = build/broker build/flight_node build/decision_node build/race_demo \
       build/schedsim build/inversion_live build/load_test build/bus_bench \
       build/deicing_node build/ai_sched

all: $(BINS) python/entities.py

build:
	mkdir -p build

build/%.o: src/%.c include/*.h include/entities.def | build
	$(CC) $(CFLAGS) -c $< -o $@

$(LIB): $(OBJ)
	ar rcs $@ $^

build/broker: broker/broker.c $(LIB)
	$(CC) $(CFLAGS) $< $(LIB) -o $@ $(LDFLAGS)

build/flight_node: nodes/flight_node.c $(LIB)
	$(CC) $(CFLAGS) $< $(LIB) -o $@ $(LDFLAGS)

build/decision_node: nodes/decision_node.c $(LIB)
	$(CC) $(CFLAGS) $< $(LIB) -o $@ $(LDFLAGS)

build/race_demo: tests/race_demo.c $(LIB)
	$(CC) $(CFLAGS) $< $(LIB) -o $@ $(LDFLAGS)

build/inversion_live: tests/inversion_live.c $(LIB)
	$(CC) $(CFLAGS) $< $(LIB) -o $@ $(LDFLAGS)

build/deicing_node: examples/deicing_node.c $(LIB)
	$(CC) $(CFLAGS) $< $(LIB) -o $@ $(LDFLAGS)

build/load_test: tests/load_test.c $(LIB)
	$(CC) $(CFLAGS) $< $(LIB) -o $@ $(LDFLAGS)

build/bus_bench: tests/bus_bench.c $(LIB)
	$(CC) $(CFLAGS) $< $(LIB) -o $@ $(LDFLAGS)

build/schedsim: tools/schedsim.c $(LIB)
	$(CC) $(CFLAGS) $< $(LIB) -o $@ $(LDFLAGS)

demo: all
	./run_demo.sh

tutorial: all
	./run_tutorial.sh

# regenerate the Python classes after editing include/entities.def
entities: python/entities.py

python/entities.py: include/entities.def tools/gen_entities.py
	python3 tools/gen_entities.py include/entities.def > $@

clean:
	rm -rf build

.PHONY: all demo tutorial entities clean

build/ai_sched: tests/ai_sched.c tests/ai_sched_data.h include/risk_model.h $(LIB)
	$(CC) $(CFLAGS) $< $(LIB) -o $@ $(LDFLAGS)
