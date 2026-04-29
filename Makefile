.PHONY: all csharp c java go rust clean

all: csharp rust c java go

csharp:
	@echo "==> C# (.NET 10)"
	@cd csharp && dotnet run -c Release bench.cs

rust:
	@echo "==> Rust"
	@cd rust && cargo run --release --quiet

ZLIB_NG_PREFIX ?= /opt/homebrew/opt/zlib-ng-compat
c:
	@echo "==> C (clang -O3, zlib-ng)"
	@cd c && clang -O3 -I$(ZLIB_NG_PREFIX)/include -L$(ZLIB_NG_PREFIX)/lib -o captcha captcha.c -lz -lm && ./captcha

JAVA_HOME ?= /opt/homebrew/opt/openjdk
java:
	@echo "==> Java (JDK 22+, FFM + zlib-ng)"
	@cd java && $(JAVA_HOME)/bin/javac Captcha.java && $(JAVA_HOME)/bin/java --enable-native-access=ALL-UNNAMED Captcha

go:
	@echo "==> Go"
	@cd go && go run captcha.go

clean:
	@rm -f c/captcha
	@rm -rf rust/target
	@rm -f java/*.class
