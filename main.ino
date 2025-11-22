#include <SPI.h>
#include <SdFat.h>
//#include <TFT_eSPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ILI9341.h>
#include <Adafruit_ImageReader.h>
#include <Adafruit_SPIFlash.h>    // SPI / QSPI flash library


// --- SD Card Pin Definition ---
#define SD_CS 5 // Connects to the CS pin of your SD card module


// --- DISPLAY PIN DEFINITIONS ---
// IMPORTANT: These must match your physical wiring. 
// GPIO 2 and 4 are often used for ESP32 functions (like the blue LED).
#define TFT_CS 2 // GPIO 2 (Chip Select)
#define TFT_DC 4 // GPIO 4 (Data/Command)
#define TFT_RST 15 // GPIO 15 (Reset)
#define TFT_MOSI 23 // Default MOSI for VSPI
#define TFT_SCLK 18 // Default SCK for VSPI

// --- TFT Display Setup (using Adafruit) ---
// Adafruit constructor: (TFT_CS, TFT_DC, TFT_MOSI, TFT_SCLK, TFT_RST, TFT_MISO)
// We only need CS, DC, and RST if using hardware SPI (which we are, using default pins 18/23).
// If your display module does *not* have a separate MISO pin (most don't), use the basic constructor:
Adafruit_ILI9341 tft = Adafruit_ILI9341(TFT_CS, TFT_DC, TFT_RST);

// Use the SdFat object type
SdFat SD_CARD; 

// Instantiate the ImageReader, passing it the SdFat object
// This resolves the error: "no matching function for call to 'Adafruit_ImageReader::Adafruit_ImageReader(fs::SDFS&)'"
Adafruit_ImageReader reader(SD_CARD);
Adafruit_Image img;

// --- BUTTON PIN DEFINITIONS ---
#define BUTTON_UP     13  // Browse Up/Previous
#define BUTTON_DOWN   12  // Browse Down/Next
#define BUTTON_ENTER  26  // Action/Select

// --- GLOBAL CONSTANTS ---
#define MAX_NAME_LEN 20      // Length for Pokemon name (e.g., Bulbasaur)
#define MAX_TYPES 2          // Maximum number of types a Pokemon can have
#define MAX_TYPE_LEN 15      // Length for Type names (e.g., Grass, Poison)
#define MAX_WEAKNESSES 7     // Maximum number of weaknesses
#define MAX_BUFFER_LEN 30    // General buffer size for temporary number parsing
#define MAX_PATH_LEN 24      // Path length for image files
#define TOTAL_POKEMON 151    // Total Pokemon in your list
#define TYPE_ICON_SIZE 38    // Type icons are 24x24 pixels

// --- GLOBAL STRUCT DEFINITION ---

struct PokemonData {
    int number;
    char name[MAX_NAME_LEN];
    
    // Type array - stores up to 2 types
    char types[MAX_TYPES][MAX_TYPE_LEN];
    int typeCount;  // Actual number of types (1 or 2)
    
    float height;  // in meters
    float weight;  // in kilograms
    
    int captRate;
    
    // Weakness array - stores up to 7 weaknesses
    char weaknesses[MAX_WEAKNESSES][MAX_TYPE_LEN];
    int weaknessCount;  // Actual number of weaknesses
    
    // Image paths (lightweight - only ~25 bytes each)
    char pokemonImagePath[MAX_PATH_LEN];  // e.g., "/1.bmp"
    char typeIconPaths[MAX_TYPES][MAX_PATH_LEN];  // e.g., "/grass.bmp"
    char weaknessIconPaths[MAX_WEAKNESSES][MAX_PATH_LEN];  // e.g., "/fire.bmp"
};


// Structure to hold BMP file information
struct BMPInfo {
  uint32_t fileSize;
  uint32_t imageOffset;    // Where pixel data starts in file
  uint32_t headerSize;
  int32_t width;
  int32_t height;
  uint16_t planes;
  uint16_t bitsPerPixel;
  uint32_t compression;
  uint32_t imageSize;
};


// --- DEBOUNCE/STATE CONTROL ---
unsigned long lastDebounceTime = 0; 
const unsigned long debounceDelay = 200; // 200ms debounce for smoother browsing


// --- POKEDEX STATE VARIABLES ---
PokemonData currentPokemon; // Global variable to hold the currently loaded Pokémon
int currentPokemonIndex = 1;
bool inMenu = true;


// --- FUNCTION PROTOTYPES ---
bool loadPokemonData(int index);
void displayPokemon(int index);
void handleButtonPresses();
void readField(File32 &file, char *buffer, size_t maxLen);
bool displayBMPImage(const char* filename, int16_t x, int16_t y);
File32 openBMPFile(const char* filename);
bool readBMPHeader(File32 &bmpFile, BMPInfo &info);
bool validateBMPFormat(const BMPInfo &info);
void drawPixelRow(int16_t x, int16_t y, int16_t width, uint16_t* pixelBuffer);
uint16_t convertRGB888toRGB565(uint8_t r, uint8_t g, uint8_t b);
bool readBMPRow(File &bmpFile, const BMPInfo &info, int row, uint16_t* pixelBuffer);








// =======================================================
// SETUP
// =======================================================
void setup() {
  Serial.begin(115200);
  delay(1000); // Give serial time to initialize
  
  Serial.println("\n\n=== POKEDEX STARTING ===");

  // 1. Display Initialization
  Serial.println("Initializing display...");
  tft.begin();
  tft.setRotation(0);
  tft.fillScreen(ILI9341_BLACK);
  Serial.println("Display initialized!");

  // 2. SD Card Initialization
  tft.setTextSize(2);
  tft.setTextColor(ILI9341_CYAN);
  tft.setCursor(10, 10);
  tft.println("Initializing SD...");
  Serial.println("Initializing SD card...");

  // Try lower speed for Wokwi compatibility
  if (!SD_CARD.begin(SD_CS, SD_SCK_MHZ(4))) {
    Serial.println("SD CARD INIT FAILED!");
    tft.setTextColor(ILI9341_RED);
    tft.setCursor(10, 40);
    tft.println("SD FAIL!");
    while (true) {
      delay(1000);
    }
  }

  Serial.println("SD card initialized successfully!");
  tft.setTextColor(ILI9341_GREEN);
  tft.setCursor(10, 40);
  tft.println("SD LOADED!");
  delay(1000);

  // List files on SD card for debugging
  Serial.println("\n=== Files on SD card ===");
  File32 root = SD_CARD.open("/");
  while (true) {
    File32 entry = root.openNextFile();
    if (!entry) break;
    
    Serial.print("  ");
    Serial.print(entry.name());
    Serial.print(" - ");
    Serial.print(entry.fileSize());
    Serial.println(" bytes");
    entry.close();
  }
  root.close();
  Serial.println("========================\n");

  // Test if CSV file exists
  Serial.println("Checking for FirstGenPokemon.csv...");
  if (SD_CARD.exists("/FirstGenPokemon.csv")) {
    Serial.println("CSV file found!");
  } else {
    Serial.println("WARNING: CSV file not found!");
    Serial.println("Make sure file is named exactly: FirstGenPokemon.csv");
  }

  // Start with the menu page
  Serial.println("\nDisplaying menu page...");
  displayMenuPage();

pinMode(BUTTON_UP, INPUT); 
pinMode(BUTTON_DOWN, INPUT); 
pinMode(BUTTON_ENTER, INPUT);
  
  Serial.println("Setup complete!\n");
}
// =======================================================
// LOOP
// =======================================================
void loop() {
  if ((millis() - lastDebounceTime) > debounceDelay) {
    if (inMenu) {
      handleMenuButton();
    } else {
      handleButtonPresses();
    }
  }
}


/**
 * Display the menu/splash screen with Pokeball ASCII art
 */
void displayMenuPage() {
    tft.fillScreen(ILI9341_BLACK);
    
    // Draw border
    tft.drawRect(2, 2, tft.width() - 4, tft.height() - 4, ILI9341_RED);
    
    // Title at top
    tft.setTextSize(3);
    tft.setTextColor(ILI9341_YELLOW);
    int16_t x1, y1;
    uint16_t w, h;
    tft.getTextBounds("PokeDex v1", 0, 0, &x1, &y1, &w, &h);
    tft.setCursor((tft.width() - w) / 2, 15);
    tft.print("PokeDex v1");
    
    // Draw Pokeball ASCII art (scaled down to fit screen)
    // Using a smaller, simpler version
    tft.setTextSize(1);
    tft.setTextColor(ILI9341_WHITE);
    
    const char* pokeball[] = {
        "       .::::::.       ",
        "    .:::::::::::.     ",
        "   :::::::::::::::    ",
        "  :::::::::::::::::   ",
        " :::::::::::::::::::  ",
        "::::::::::::::::::::: ",
        "::::::::::::::::::::: ",
        "==================== ",
        "==================== ",
        "::::::::::::::::::::: ",
        "::::::::::::::::::::: ",
        " :::::::::::::::::::  ",
        "  :::::::::::::::::   ",
        "   :::::::::::::::    ",
        "    .:::::::::::.     ",
        "       .::::::.       "
    };
    
    int startY = 60;
    int startX = 45;
    
    for (int i = 0; i < 16; i++) {
        // Color the top half red, bottom half white, middle black
        if (i < 7) {
            tft.setTextColor(ILI9341_RED);
        } else if (i < 9) {
            tft.setTextColor(ILI9341_WHITE);
        } else {
            tft.setTextColor(ILI9341_WHITE);
        }
        
        tft.setCursor(startX, startY + (i * 8));
        tft.print(pokeball[i]);
    }
    
    // Draw center circle (Pokeball button)
    tft.fillCircle(tft.width() / 2, 120, 15, ILI9341_BLACK);
    tft.drawCircle(tft.width() / 2, 120, 15, ILI9341_WHITE);
    tft.fillCircle(tft.width() / 2, 120, 8, ILI9341_WHITE);
    tft.drawCircle(tft.width() / 2, 120, 8, ILI9341_BLACK);
    
    // "Press Enter to Begin" text with blinking effect
    tft.setTextSize(2);
    tft.setTextColor(ILI9341_GREEN);
    tft.getTextBounds("Press ENTER", 0, 0, &x1, &y1, &w, &h);
    tft.setCursor((tft.width() - w) / 2, 220);
    tft.print("Press ENTER");
    
    tft.getTextBounds("to begin", 0, 0, &x1, &y1, &w, &h);
    tft.setCursor((tft.width() - w) / 2, 240);
    tft.print("to begin");
    
    // Info at bottom
    tft.setTextSize(1);
    tft.setTextColor(ILI9341_CYAN);
    tft.setCursor(65, 280);
    tft.print("Gen 1 - 151 Pokemon");
    
    Serial.println("Menu page displayed");
}

/**
 * Handle button press on menu page
 */
void handleMenuButton() {
  if (digitalRead(BUTTON_ENTER) == HIGH) {
    Serial.println("Enter pressed - Starting Pokedex");
    inMenu = false;
    lastDebounceTime = millis();
    displayPokemon(currentPokemonIndex);
  }
}

// =======================================================
// POKEDEX CORE FUNCTIONS
// =======================================================


/**
 * Helper function: Reads a field from the file stream until it hits a comma (,), 
 * newline (\n), or carriage return (\r). Stores the result in a char buffer.
 * This is the crucial function for preventing memory fragmentation.
 */
void readField(File32 &file, char *buffer, size_t maxLen) {
    size_t i = 0;
    // 1. Skip leading delimiters (if file pointer is on one)
    while (file.available()) {
        char c = file.peek();
        if (c == ',' || c == '\n' || c == '\r') {
            file.read(); // Consume the delimiter
        } else {
            break; // Found the start of data
        }
    }
    
    // 2. Read the field content
    while (file.available()) {
        char c = file.read();
        
        if (c == ',' || c == '\n' || c == '\r') {
            // Handle Windows line endings (\r\n)
            if (c == '\r' && file.peek() == '\n') {
                file.read();
            }
            break; // End of field
        }
        
        if (i < (maxLen - 1)) {
            buffer[i++] = c;
        }
        // If buffer is full, we keep reading to discard the rest
        // of the field to stay aligned.
    }
    buffer[i] = '\0'; // Null-terminate the string
}


/**
 * Loads the data for the Pokemon at the given 1-based index by safely reading 
 * the CSV file and parsing all 35 fields without using the Arduino 'String' class.
 * @param index The 1-based index of the Pokemon line to read (e.g., 1 for Bulbasaur).
 * @return true if data was loaded, false otherwise.
 */
bool loadPokemonData(int index) {
    File32 dataFile = SD_CARD.open("/FirstGenPokemonS.csv", O_RDONLY);
    if (!dataFile) {
        Serial.println("CSV FILE ERR: Could not open FirstGenPokemon.csv");
        return false;
    }
    
    // Skip Header Row
    while (dataFile.available() && dataFile.peek() != '\n' && dataFile.peek() != '\r') {
        dataFile.read();
    }
    if (dataFile.peek() == '\r') dataFile.read();
    if (dataFile.peek() == '\n') dataFile.read();

    // Skip to the correct line
    for (int i = 1; i < index; i++) {
        while (dataFile.available() && dataFile.peek() != '\n' && dataFile.peek() != '\r') {
            dataFile.read();
        }
        if (dataFile.peek() == '\r') dataFile.read();
        if (dataFile.peek() == '\n') dataFile.read();
        
        if (!dataFile.available()) {
             Serial.printf("CSV PARSE ERR: Reached EOF while skipping to index %d\n", index);
             dataFile.close();
             return false;
        }
    }
    
    if (!dataFile.available()) {
        dataFile.close();
        Serial.printf("CSV PARSE ERR: Pokemon index %d not found\n", index);
        return false;
    }
    
    char buffer[MAX_BUFFER_LEN]; 
    
    // 0. Number (int)
    readField(dataFile, buffer, sizeof(buffer));
    currentPokemon.number = atoi(buffer);
    Serial.printf("Reading Pokemon #%d\n", currentPokemon.number);
    
    // 1. Name (char[])
    readField(dataFile, currentPokemon.name, MAX_NAME_LEN);
    Serial.printf("Name: %s\n", currentPokemon.name);
    
    // 2. Types (int - number of types)
    readField(dataFile, buffer, sizeof(buffer));
    currentPokemon.typeCount = atoi(buffer);
    Serial.printf("Type count: %d\n", currentPokemon.typeCount);
    
    // 3. Type1
    readField(dataFile, currentPokemon.types[0], MAX_TYPE_LEN);
    Serial.printf("Type1: %s\n", currentPokemon.types[0]);
    
    // 4. Type2 (only read if typeCount is 2)
    readField(dataFile, currentPokemon.types[1], MAX_TYPE_LEN);
    if (currentPokemon.typeCount >= 2) {
        Serial.printf("Type2: %s\n", currentPokemon.types[1]);
    }
    
    // 5. Height (float)
    readField(dataFile, buffer, sizeof(buffer));
    currentPokemon.height = atof(buffer);
    
    // 6. Weight (float)
    readField(dataFile, buffer, sizeof(buffer));
    currentPokemon.weight = atof(buffer);
    
    // 7. Capt_Rate (int)
    readField(dataFile, buffer, sizeof(buffer));
    currentPokemon.captRate = atoi(buffer);
    
    // 8. Weaknesses (int - number of weaknesses)
    readField(dataFile, buffer, sizeof(buffer));
    currentPokemon.weaknessCount = atoi(buffer);
    Serial.printf("Weakness count: %d\n", currentPokemon.weaknessCount);
    
    // 9-15. Individual weaknesses (read based on weaknessCount)
    for (int i = 0; i < MAX_WEAKNESSES; i++) {
        readField(dataFile, currentPokemon.weaknesses[i], MAX_TYPE_LEN);
        if (i < currentPokemon.weaknessCount) {
            Serial.printf("Weakness%d: %s\n", i+1, currentPokemon.weaknesses[i]);
        }
    }

    Serial.printf("Data Loaded: #%d - %s\n", currentPokemon.number, currentPokemon.name);
    Serial.printf("Height: %.2fm, Weight: %.2fkg\n", currentPokemon.height, currentPokemon.weight);
    Serial.printf("Types (%d): ", currentPokemon.typeCount);
    for (int i = 0; i < currentPokemon.typeCount; i++) {
        Serial.printf("%s ", currentPokemon.types[i]);
    }
    Serial.printf("\nWeaknesses (%d): ", currentPokemon.weaknessCount);
    for (int i = 0; i < currentPokemon.weaknessCount; i++) {
        Serial.printf("%s ", currentPokemon.weaknesses[i]);
    }
    Serial.println();
    
    // Build image paths
    sprintf(currentPokemon.pokemonImagePath, "/%d.bmp", currentPokemon.number);
    
    // Build type icon paths (use names as-is with capital first letter)
    for (int i = 0; i < currentPokemon.typeCount; i++) {
        sprintf(currentPokemon.typeIconPaths[i], "/%s.bmp", currentPokemon.types[i]);
    }
    
    // Build weakness icon paths
    for (int i = 0; i < currentPokemon.weaknessCount; i++) {
        sprintf(currentPokemon.weaknessIconPaths[i], "/%s.bmp", currentPokemon.weaknesses[i]);
    }
    
    dataFile.close();
    return true;
}


// =======================================================
// UPDATED: Display Pokemon in Portrait Mode
// Layout:
// - Number & Name (centered at top)
// - Pokemon Image (centered)
// - Type: [icon] [icon]
// - HT: __m  WT: __kg
// - Weakness: [icon] [icon] [icon] ...
// - Capture Rate: __
// =======================================================
void displayPokemon(int index) {
    if (!loadPokemonData(index)) {
        tft.fillScreen(ILI9341_BLACK);
        tft.setTextColor(ILI9341_RED);
        tft.setCursor(10, 10);
        tft.print("Error loading #");
        tft.print(index);
        return;
    }
    
    // Clear screen and draw border
    tft.fillScreen(ILI9341_WHITE); 
    tft.drawRect(2, 2, tft.width() - 2, tft.height() - 2, ILI9341_BLACK);
    
    int yPos = 10;  // Current Y position tracker
    
    // --- 1. NUMBER AND NAME (CENTERED) ---
    tft.setTextSize(2);
    tft.setTextColor(ILI9341_BLACK);
    
    // Calculate center position for number
    char numStr[10];
    sprintf(numStr, "#%d", currentPokemon.number);
    int16_t x1, y1;
    uint16_t w, h;
    tft.getTextBounds(numStr, 0, 0, &x1, &y1, &w, &h);
    int numX = (tft.width() - w) / 2;
    tft.setCursor(numX, yPos);
    tft.print(numStr);
    yPos += h + 5;
    
    // Calculate center position for name
    tft.setTextSize(3);
    tft.getTextBounds(currentPokemon.name, 0, 0, &x1, &y1, &w, &h);
    int nameX = (tft.width() - w) / 2;
    tft.setCursor(nameX, yPos);
    tft.print(currentPokemon.name);
    yPos += h + 10;
    
    // --- 2. POKEMON IMAGE (CENTERED) ---
    // Assuming 96x96 image size, adjust if different
    int imgSize = 56;
    int imgX = (tft.width() - imgSize) / 2;
    displayBMPImage(currentPokemon.pokemonImagePath, imgX, yPos);
    yPos += imgSize + 10;
    
    // --- 3. TYPE: [ICON] [ICON] ---
    tft.setTextSize(1);
    tft.setTextColor(ILI9341_BLACK);
    tft.setCursor(10, (yPos+10));
    tft.print("Type:");
    
    // Draw type icons after "Type:" label
    int typeIconX = 90;
    for (int i = 0; i < currentPokemon.typeCount; i++) {
        displayBMPImage(currentPokemon.typeIconPaths[i], typeIconX, yPos);
        typeIconX += TYPE_ICON_SIZE + 4; // Icon + spacing
    }
    yPos += TYPE_ICON_SIZE + 4;
    
    // --- 4. HEIGHT AND WEIGHT ---
    tft.setTextSize(2);
    tft.setTextColor(ILI9341_DARKGREY);
    tft.setCursor(10, yPos);
    tft.printf("HT:%.1fm  WT:%.1fkg", currentPokemon.height, currentPokemon.weight);
    yPos += 40;
    
    // --- 5. WEAKNESS: [ICON] [ICON] [ICON] ... ---
    tft.setTextSize(1);
    tft.setTextColor(ILI9341_BLACK);
    tft.setCursor(10, yPos); //80 because manually making it centered on screen
    tft.print("Weakness:");
    yPos += 20;
    
    // Draw weakness icons (wrap to multiple lines if needed)
    int weakIconX = 10;
    int weakIconY = yPos;
    int iconsPerRow = (tft.width() - 20) / (TYPE_ICON_SIZE + 4); // How many fit per row
    
    for (int i = 0; i < currentPokemon.weaknessCount; i++) {
        if (i > 0 && i % iconsPerRow == 0) {
            // Move to next row
            weakIconY += TYPE_ICON_SIZE + 4;
            weakIconX = 10;
        }
        displayBMPImage(currentPokemon.weaknessIconPaths[i], weakIconX, weakIconY);
        weakIconX += TYPE_ICON_SIZE + 4;
    }
    yPos = weakIconY + TYPE_ICON_SIZE + 10;
    
    // --- 6. CAPTURE RATE ---
    tft.setTextSize(2);
    tft.setTextColor(ILI9341_DARKGREY);
    tft.setCursor(10, yPos);
    tft.printf("Capture Rate: %d%%", currentPokemon.captRate);
}

// =======================================================
// BMP Display Functions
// =======================================================
bool displayBMPImage(const char* filename, int16_t x, int16_t y) {
  Serial.println("\n=== Starting BMP Display Process ===");
  
  // Step 1: Open the file
  File32 bmpFile = openBMPFile(filename);
  if (!bmpFile) {
    return false;
  }
  
  // Step 2: Read BMP header
  BMPInfo info;
  if (!readBMPHeader(bmpFile, info)) {
    bmpFile.close();
    return false;
  }
  
  // Step 3: Validate format
  if (!validateBMPFormat(info)) {
    bmpFile.close();
    return false;
  }
  
  // Step 4: Allocate buffer for one row of pixels
  uint16_t* pixelBuffer = (uint16_t*)malloc(info.width * sizeof(uint16_t));
  if (!pixelBuffer) {
    Serial.println("ERROR: Failed to allocate pixel buffer!");
    bmpFile.close();
    return false;
  }
  
  Serial.println("Drawing image...");
  
  // Step 5: Read and draw each row
  for (int row = 0; row < info.height; row++) {
    // Read one row from file
    readBMPRow(bmpFile, info, row, pixelBuffer);
    
    // Draw row to display
    drawPixelRow(x, y + row, info.width, pixelBuffer);
    
    // Print progress every 10 rows
    if (row % 10 == 0) {
      Serial.print("Drawing row: ");
      Serial.print(row);
      Serial.print(" / ");
      Serial.println(info.height);
    }
  }
  
  // Step 6: Cleanup
  free(pixelBuffer);
  bmpFile.close();
  
  Serial.println("=== BMP Display Complete! ===\n");
  return true;
}


// =======================================================
// FUNCTION 1.1: Open BMP file from SD card
// =======================================================
File32 openBMPFile(const char* filename) {
  Serial.print("Opening file: ");
  Serial.println(filename);
  
  // Open file using SdFat library (not SD library)
  File32 bmpFile = SD_CARD.open(filename, O_RDONLY);
  
  if (!bmpFile) {
    Serial.println("ERROR: Failed to open file!");
    return File();  // Return empty file object
  }
  
  Serial.print("File opened. Size: ");
  Serial.print(bmpFile.fileSize());
  Serial.println(" bytes");
  
  return bmpFile;
}


// =======================================================
// FUNCTION 1.2: Read and validate BMP header
// =======================================================
bool readBMPHeader(File32 &bmpFile, BMPInfo &info) {
  // BMP files start with "BM" signature
  uint8_t signature[2];
  bmpFile.read(signature, 2);
  
  if (signature[0] != 'B' || signature[1] != 'M') {
    Serial.println("ERROR: Not a BMP file! (Missing 'BM' signature)");
    return false;
  }
  
  Serial.println("Valid BMP signature found");
  
  // Read file size (4 bytes)
  bmpFile.read(&info.fileSize, 4);
  
  // Skip reserved fields (4 bytes)
  bmpFile.seekSet(bmpFile.position() + 4);
  
  // Read offset to pixel data (4 bytes)
  bmpFile.read(&info.imageOffset, 4);
  
  // Read DIB header size (4 bytes)
  bmpFile.read(&info.headerSize, 4);
  
  // Read image dimensions (4 bytes each)
  bmpFile.read(&info.width, 4);
  bmpFile.read(&info.height, 4);
  
  // Read color planes (2 bytes)
  bmpFile.read(&info.planes, 2);
  
  // Read bits per pixel (2 bytes)
  bmpFile.read(&info.bitsPerPixel, 2);
  
  // Read compression method (4 bytes)
  bmpFile.read(&info.compression, 4);
  
  // Read image size (4 bytes)
  bmpFile.read(&info.imageSize, 4);
  
  // Print info for debugging
  Serial.println("=== BMP Header Info ===");
  Serial.print("Width: "); Serial.println(info.width);
  Serial.print("Height: "); Serial.println(info.height);
  Serial.print("Bits per pixel: "); Serial.println(info.bitsPerPixel);
  Serial.print("Compression: "); Serial.println(info.compression);
  Serial.print("Image offset: "); Serial.println(info.imageOffset);
  
  return true;
}


// =======================================================
// FUNCTION 2: Draw pixel buffer to display
// =======================================================
void drawPixelRow(int16_t x, int16_t y, int16_t width, uint16_t* pixelBuffer) {
  // Set drawing window for this row
  tft.startWrite();
  tft.setAddrWindow(x, y, width, 1);
  
  // Write pixel data
  tft.writePixels(pixelBuffer, width);
  
  tft.endWrite();
}




// =======================================================
// FUNCTION 3: Validate BMP format (check if we can display it)
// =======================================================
bool validateBMPFormat(const BMPInfo &info) {
  // Check for unsupported features
  if (info.compression != 0) {
    Serial.println("ERROR: Compressed BMP not supported!");
    return false;
  }
  
  if (info.bitsPerPixel != 24 && info.bitsPerPixel != 16) {
    Serial.print("ERROR: Only 24-bit and 16-bit BMP supported. This is: ");
    Serial.print(info.bitsPerPixel);
    Serial.println("-bit");
    return false;
  }
  
  if (info.width <= 0 || info.height <= 0) {
    Serial.println("ERROR: Invalid image dimensions!");
    return false;
  }
  
  Serial.println("BMP format validated successfully!");
  return true;
}

// =======================================================
// FUNCTION 4: Convert RGB888 to RGB565 color format
// =======================================================
uint16_t convertRGB888toRGB565(uint8_t r, uint8_t g, uint8_t b) {
  // ILI9341 uses 16-bit RGB565 format:
  // RRRRR GGGGGG BBBBB (5 bits red, 6 bits green, 5 bits blue)
  return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
}

// =======================================================
// FUNCTION 5: Read one row of pixels from BMP file
// =======================================================
bool readBMPRow(File &bmpFile, const BMPInfo &info, int row, uint16_t* pixelBuffer) {
  // BMP files store rows from bottom to top
  // Calculate row padding (BMP rows are padded to 4-byte boundaries)
  int bytesPerPixel = info.bitsPerPixel / 8;
  int rowSize = info.width * bytesPerPixel;
  int padding = (4 - (rowSize % 4)) % 4;
  int paddedRowSize = rowSize + padding;
  
  // Calculate file position for this row
  // Note: BMP stores bottom row first, so we need to flip
  int fileRow = (info.height - 1) - row;
  uint32_t rowPosition = info.imageOffset + (fileRow * paddedRowSize);
  
  // Seek to row position
  bmpFile.seekSet(rowPosition);
  
  // Read pixel data
  for (int x = 0; x < info.width; x++) {
    if (info.bitsPerPixel == 24) {
      // Read 24-bit RGB (stored as BGR in BMP)
      uint8_t b = bmpFile.read();
      uint8_t g = bmpFile.read();
      uint8_t r = bmpFile.read();
      
      // Convert to RGB565
      pixelBuffer[x] = convertRGB888toRGB565(r, g, b);
      
    } else if (info.bitsPerPixel == 16) {
      // Read 16-bit color directly
      uint8_t low = bmpFile.read();
      uint8_t high = bmpFile.read();
      pixelBuffer[x] = (high << 8) | low;
    }
  }
  
  return true;
}













// =======================================================
// Button Handling
// =======================================================
void handleButtonPresses() {
  bool buttonPressed = false;

  // Changed to HIGH because of INPUT_PULLDOWN
  if (digitalRead(BUTTON_UP) == HIGH) {
    currentPokemonIndex--;
    if (currentPokemonIndex < 1) {
        currentPokemonIndex = TOTAL_POKEMON;
    }
    buttonPressed = true;
  }
  
  else if (digitalRead(BUTTON_DOWN) == HIGH) {
    currentPokemonIndex++;
    if (currentPokemonIndex > TOTAL_POKEMON) {
        currentPokemonIndex = 1;
    }
    buttonPressed = true;
  }
  
  else if (digitalRead(BUTTON_ENTER) == HIGH) {
    tft.fillRect(10, tft.height() - 30, tft.width() - 20, 25, ILI9341_BLUE);
    tft.setTextColor(ILI9341_WHITE);
    tft.setTextSize(2);
    tft.setCursor(40, tft.height() - 27);
    tft.print("SELECTED!");
    buttonPressed = true;
    delay(500);
    displayPokemon(currentPokemonIndex);
  }

  if (buttonPressed) {
    lastDebounceTime = millis();
    if (digitalRead(BUTTON_UP) == HIGH || digitalRead(BUTTON_DOWN) == HIGH) {
        displayPokemon(currentPokemonIndex);
    }
  }
}