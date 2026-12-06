CXX      := g++
CXXFLAGS := -O2 -fPIE -std=c++17 -w -DHAVE_LIBASOUND=1 \
            -Isrc -Ithird_party/imgui -Ithird_party/imgui/backends \
            $(shell sdl2-config --cflags)

LDFLAGS  := $(shell sdl2-config --libs) -lGL -lasound -ljack -lpthread -ldl

TARGET   := tapiir_modern

SRCS := src/main.cxx \
        src/alsaio.cxx \
        src/jackio.cxx \
        src/FileIO.cxx \
        src/GUI.cxx \
        src/GUI_Modals.cxx \
        third_party/imgui/imgui.cpp \
        third_party/imgui/imgui_draw.cpp \
        third_party/imgui/imgui_tables.cpp \
        third_party/imgui/imgui_widgets.cpp \
        third_party/imgui/backends/imgui_impl_sdl2.cpp \
        third_party/imgui/backends/imgui_impl_opengl3.cpp

OBJS := $(addsuffix .o, $(basename $(SRCS)))

.PHONY: all setup clean install

all: $(TARGET)

setup:
	mkdir -p third_party
	@if [ ! -d "third_party/imgui" ]; then \
		HOST="github.com"; USER="ocornut"; REPO="imgui.git"; \
		git clone --depth 1 "https://$${HOST}/$${USER}/$${REPO}" third_party/imgui; \
	fi

$(TARGET): $(OBJS)
	$(CXX) $(OBJS) -o $@ $(LDFLAGS)

%.o: %.cxx
	$(CXX) $(CXXFLAGS) -c $< -o $@

%.o: %.cpp
	$(CXX) $(CXXFLAGS) -c $< -o $@

install: $(TARGET)
	install -m 755 $(TARGET) /usr/local/bin/$(TARGET)

clean:
	rm -f $(OBJS) $(TARGET)
