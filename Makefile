SHELL := /bin/bash
DEB_VER := 0.$$(date '+%y%m%d.%H%M')+$$(git rev-parse --short HEAD)
CLEAN_VER := $$([[ -z $$(git status -s) ]] || echo '.dirty')
CMAKE_INSTALL_PREFIX ?= /usr

.PHONY: format format_python format_cmakelists clean

# 格式化 C++ 代码
format:
	@echo ""
	@echo "###################################################"
	@echo "# Format C++ with clang-format"
	@echo "###################################################"
	@echo ""
	@for dir in example include src; do \
		echo "Formatting $$dir/*"; \
		find $$dir/ -iname '*.h' -o -iname '*.hpp' -o -iname '*.cpp' | xargs clang-format -i -style=file; \
		echo "Succeeded"; \
	done

# 格式化 CMakeLists.txt
format_cmakelists:
	@echo ""
	@echo "###################################################"
	@echo "# Format CMakeLists.txt with cmake-format"
	@echo "###################################################"
	@echo ""
	@for dir in .; do \
		echo "Formatting $$dir/CMakeLists.txt"; \
		find $$dir/ -iname 'CMakeLists.txt' | xargs cmake-format -i; \
		echo "Succeeded"; \
	done
	@echo ""

# 清理构建目录
clean:
	@rm -rf build
