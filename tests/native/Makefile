# Tests of the hardware-independent code, on the computer. Same targets as arduino-steami-lib.
#   make test-native        every suite
#   make test-native-asan   the same under AddressSanitizer and UndefinedBehaviorSanitizer

# Unity v2.6.1
UNITY_COMMIT := cbcd08fa7de711053a3deec6339ee89cad5d2697
UNITY        := .build/unity-$(UNITY_COMMIT)
SUITES       := $(patsubst %/test_main.cpp,%,$(wildcard test_*/test_main.cpp))
FLAGS        := -g -O1 -Wall -Wextra -Werror -I../../inc -I$(UNITY)/src
SANITIZERS   := -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer

.PHONY: test-native test-native-asan clean

test-native: $(SUITES:%=.build/plain/%)
	@set -e; for suite in $^; do echo "== $$suite"; ./$$suite; done

test-native-asan: $(SUITES:%=.build/asan/%)
	@set -e; for suite in $^; do echo "== $$suite"; ./$$suite; done

.build/asan/%: FLAGS += $(SANITIZERS)

# Always rebuilt: the suites are small, and this follows every change of the headers.
define BUILD
@mkdir -p $(@D)
$(CC) $(FLAGS) -c $(UNITY)/src/unity.c -o $@.unity.o
$(CXX) -std=c++17 $(FLAGS) $< $@.unity.o -o $@
endef

.build/plain/%: %/test_main.cpp $(UNITY) FORCE
	$(BUILD)

.build/asan/%: %/test_main.cpp $(UNITY) FORCE
	$(BUILD)

$(UNITY):
	git init -q $@.tmp
	git -C $@.tmp fetch -q --depth 1 https://github.com/ThrowTheSwitch/Unity $(UNITY_COMMIT)
	git -C $@.tmp checkout -q FETCH_HEAD
	mv $@.tmp $@

FORCE:

clean:
	rm -rf .build
