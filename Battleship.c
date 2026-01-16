#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <stdbool.h>
#include <time.h>    
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>

// Enum for ship type
typedef enum {NONE, CARRIER, BATTLESHIP, CRUISER, SUBMARINE, DESTROYER, DESTROYED} ShipType;

// Enum for tracking shots
typedef enum {UNTRIED, HIT, MISS} ShotStatus;

// Board dimensions: 10 * 10
const int ROWS = 10;
const int COLS = 10;

// Global grid pointers (User)
ShipType **shipGrid;        // Tracks user's ship placements
ShotStatus **shotGrid;      // Tracks user's shots at computer/enemy

// Global grid pointers (Computer - used in single-player mode)
ShipType **compShipGrid;    // Tracks computer's ship placements  
ShotStatus **compShotGrid;  // Tracks computer's shots at user

// Global game start/over flags
bool gameOver = false;
bool gameStarted = false;

// Networking globals for two-player mode
int socket_fd = -1;         // Socket file descriptor
int client_fd = -1;         // Client connection file descriptor (server only)
bool is_server = false;     // True if running as server
bool is_client = false;     // True if running as client  
bool my_turn = false;       // Tracks whose turn it is in two-player mode

// Forward Declarations
void Initialize(void);
void DisplayWorld(void);
bool AcceptInput(ShipType ship, int length);
bool UpdateState(ShipType ship, int startRow, int  startCol, int endRow, int endCol);
void TearDown(void);
int letterToRow(char ch);

// Single-player functions
void SetupSinglePlayer(void);
void TeardownSinglePlayer(void);
bool PlaceShipRandomly(ShipType **grid, ShipType ship, int length);
ShotStatus MakeSinglePlayerShot(int row, int col); 
void GetSinglePlayerShot(int *outRow, int *outCol); 
void SinglePlayerResponse(int row, int col, ShotStatus result);
bool SinglePlayerDidWin(ShipType **grid);
void PlaySinglePlayer(void);

// Two-player (networking) functions
bool InitializeTwoPlayerServer(int port);
bool InitializeTwoPlayerClient(const char *ip, int port);
void SetupTwoPlayer(void);
void PlayTwoPlayer(void);
bool NetworkSendShot(int row, int col);
bool NetworkReceiveData(char *buffer, int bufferSize);
bool NetworkSendResult(ShotStatus result);
bool NetworkReceiveResult(ShotStatus *result);
void NetworkSendReady(void);
void NetworkWaitForReady(void);
void TeardownTwoPlayer(void);
bool GetTargetInput(const char *input, int *row, int *col);

int main(int argc, char *argv[]) {
    if (argc == 1) {
        // Single player mode - no command line arguments
        Initialize();
    } else if (argc == 2) {
        // Server mode - parameter is port
        if (!InitializeTwoPlayerServer(atoi(argv[1]))) {
            return 1;
        }
        Initialize();
    } else if (argc == 3) {
        // Client mode - parameters are IP and port
        if (!InitializeTwoPlayerClient(argv[1], atoi(argv[2]))) {
            return 1;
        }
        Initialize();
    }
    // Invalid arguments - display usage information 
    else {
        printf("Usage:\n");
        printf("  Single player: %s\n", argv[0]);
        printf("  Server: %s <port>\n", argv[0]);
        printf("  Client: %s <ip> <port>\n", argv[0]);
        return 1;
    }
    
    TearDown(); // Clean up
    return 0;
}

void Initialize(void) {
    // Allocate memory for user grids
    shipGrid = malloc(ROWS * sizeof(ShipType *));
    shotGrid = malloc(ROWS * sizeof(ShotStatus *));
    
    // Check allocations
    if (!shipGrid || !shotGrid) {
        printf("Memory allocation failed\n");
        exit(1);
    }
    
    // Allocate each row of both grids and initialize them
    for (int i = 0; i < ROWS; i++) {
        shipGrid[i] = malloc(COLS * sizeof(ShipType));
        shotGrid[i] = malloc(COLS * sizeof(ShotStatus));
        
        if (!shipGrid[i] || !shotGrid[i]) {
            printf("Memory allocation failed\n");
            exit(1);
        }
        
        // Initialize each cell to empty state
        for (int j = 0; j < COLS; j++) {
            shipGrid[i][j] = NONE;
            shotGrid[i][j] = UNTRIED;
        }
    }

    srand(time(0));     // Seed the random number generator

    // Print game instructions
    if (is_server || is_client) {
        printf("\nWelcome to Battleship! (Two-Player Mode)\n");
    } else {
        printf("\nWelcome to Battleship! (Single-Player Mode)\n");
    }
    printf("--------------------------------------------------------\n");
    printf("Place your ships. Format examples:\n");
    printf("    Horizontal:  J37 means row J, columns 3 through 7\n");
    printf("    Vertical:    AE4 means column 4, rows A through E\n");
    printf("    Single-cell: Just give e.g. G6\n\n");

    DisplayWorld();     // Display the initial empty board

    // Define the ships to be placed with their types and lengths
    struct {
        ShipType ship;
        int length;
    } ships[] = {
        {CARRIER, 5},
        {BATTLESHIP, 4},
        {CRUISER, 3},
        {SUBMARINE, 2},
        {DESTROYER, 1}
    };

    // Ship placement mini-game loop (user)
    for (int i = 0; i < 5; i++) {
        bool placed = false;
        while (!placed) {   // Keep asking for input until valid placement is provided
            placed = AcceptInput(ships[i].ship, ships[i].length);
            DisplayWorld();  // Update display after each placement attemp
        }
    }

    // Determine game mode and setup accordingly
    if (is_server || is_client) {
        // Two-player mode
        SetupTwoPlayer();
    } else {
        // Single-player mode
        SetupSinglePlayer();
    }

    // Start gameplay loop
    gameStarted = true;
    if (is_server || is_client) {
        PlayTwoPlayer();
    } else {
        PlaySinglePlayer();
    }
}

bool AcceptInput(ShipType ship, int length) {
    // Get ship placement input from user
    char input[20];
    printf("Please enter a location for a ship of %d squares: ", length);
    if (!fgets(input, sizeof(input), stdin)) {
        return false;
    }

    // Remove newline character from input
    int inputLength = strlen(input);
    if (inputLength > 0 && input[inputLength - 1] == '\n') {
        input[inputLength - 1] = '\0';
        inputLength--;
    }

    // Initialize coordinates to invalid values
    int startRow = -1, endRow = -1, startCol = -1, endCol = -1;

    if (inputLength == 2) {
        // Single-cell
        startRow = endRow = letterToRow(input[0]);
        startCol = endCol = input[1] - '0';
    }
    else if (inputLength == 3) {
        // Horizontal (Letter Digit Digit)  e.g. J37
        if (isalpha(input[0]) && isdigit(input[1]) && isdigit(input[2])) {
            startRow = endRow = letterToRow(input[0]);
            startCol = input[1] - '0';
            endCol = input[2] - '0';
        }
        // Vertical (Letter Letter Digit)  e.g. AE4
        else if (isalpha(input[0]) && isalpha(input[1]) && isdigit(input[2])) {
            startRow = letterToRow(input[0]);
            endRow = letterToRow(input[1]);
            startCol = endCol = input[2] - '0';
        }
    }

    // Validate format
    if (startRow < 0 || endRow < 0 || startCol < 0 || endCol < 0 || 
        startRow >= ROWS || endRow >= ROWS ||  startCol >= COLS || endCol >= COLS) {
        printf("Location specification is not in bounds\n");
        return false;
    }

    // Check that it's either horizontal or vertical
    if (!(startRow == endRow ||  startCol == endCol)) {
        printf("Diagonal placement is not allowed.\n");
        return false;
    }

    // Calculate and check length
    int computedLength;     // Length using absolute value (always positive)
    int actualComputed;     // Actual calculated length (can be negative if backwards)
    
    if (startRow == endRow) {
        // Horizontal ship - calculate length from columns
        computedLength = abs(endCol -  startCol) + 1;
        actualComputed = endCol -  startCol + 1;
    } 
    else if ( startCol == endCol) {
        // Vertical ship - calculate length from rows
        computedLength = abs(endRow - startRow) + 1;
        actualComputed = endRow - startRow + 1;
    }

    // Check if coordinates are backwards (negative actual length)
    if (actualComputed < 0) {
        printf("Ship is %d in size, but should be %d.\n", actualComputed, length);
        return false;
    }

    // Check if calculated length matches expected ship length
    if (computedLength != length) {
        printf("Ship is %d in size, but should be %d.\n", actualComputed, length);
        return false;
    }

    return UpdateState(ship, startRow,  startCol, endRow, endCol);
}

bool UpdateState(ShipType ship, int startRow, int startCol, int endRow, int endCol) {
    // Ship placement logic
    if (ship != NONE) {
        for (int r = startRow; r <= endRow; r++)
            for (int c = startCol; c <= endCol; c++)
                if (shipGrid[r][c] != NONE) {
                    printf("Ship found at %c, %d.\n", 'A' + r, c);
                    return false;
                }

        // Place ship
        for (int r = startRow; r <= endRow; r++)
            for (int c = startCol; c <= endCol; c++)
                shipGrid[r][c] = ship; 
        
        return true;
    }   
    
    // Gameplay logic - ONLY for single player mode
    if (gameStarted && ship == NONE && !is_server && !is_client) {
        // Single player mode only
        ShotStatus userResult = MakeSinglePlayerShot(startRow, startCol);
        
        // Update user's shot grid
        shotGrid[startRow][startCol] = userResult;
        
        // Computer chooses target
        int compRow, compCol;
        GetSinglePlayerShot(&compRow, &compCol);
        
        // Computer processes shot result
        ShotStatus compResult;
        if (shipGrid[compRow][compCol] != NONE && shipGrid[compRow][compCol] != DESTROYED) {
            compResult = HIT;
        } 
        else {
            compResult = MISS;
        }
        SinglePlayerResponse(compRow, compCol, compResult);
        
        // Display results
        char* userResultText;
        if (userResult == HIT) {
            userResultText = "HIT";
        } 
        else {
            userResultText = "MISS";
        }
        printf("You fired at %c%d and %s!\n", 'A' + startRow, startCol, userResultText);

        char* compResultText;
        if (compResult == HIT) {
            compResultText = "HIT";
        } 
        else {
            compResultText = "MISS";
        }
        printf("Computer fired at %c%d and %s!\n", 'A' + compRow, compCol, compResultText);
        
        DisplayWorld();
        
        // Check victory conditions
        if (SinglePlayerDidWin(compShipGrid)) {
            printf("\nCongratulations! You sank all enemy ships!\nYou win!!!\n");
            gameOver = true;
        }
        if (SinglePlayerDidWin(shipGrid)) {
            printf("\nComputer sank all your ships!\nYou lose :(\n");
            gameOver = true;
        }
    }
    // Two-player mode is handled entirely in PlayTwoPlayer()

    return true;
}

void DisplayWorld(void) {
    // Display the user's ship board (left) and user's shot board vs computer (right)
    printf("\n-----------Your ships-----------     -------Your shots at enemy------\n");
    printf("   ");
    for (int c = 0; c < COLS; c++) printf("%2d ", c);
    printf("     ");
    printf("  ");
    for (int c = 0; c < COLS; c++) printf("%2d ", c);
    printf("\n");

    for (int r = 0; r < ROWS; r++) {
        // Left board (user's ships)
        printf("%c  ", 'A' + r);
        for (int c = 0; c < COLS; c++) {
            if (shipGrid[r][c] == NONE) {
                printf(" . "); 
            }
            else if (shipGrid[r][c] != NONE) {
                // Show the ship if it's still alive
                switch (shipGrid[r][c]) {
                    case CARRIER:    printf(" C "); break;
                    case BATTLESHIP: printf(" B "); break;
                    case CRUISER:    printf(" R "); break;
                    case SUBMARINE:  printf(" S "); break;
                    case DESTROYER:  printf(" D "); break;
                    case DESTROYED:  printf(" X "); break;  // If user's ship is hit by computer 
                    default:         printf(" . "); break;
                }
            }
        }
        printf("    ");

        // Right board (user's shots at computer)
        printf("%c  ", 'A' + r);
        for (int c = 0; c < COLS; c++) {
            if (shotGrid[r][c] == UNTRIED) printf(" . ");
            else if (shotGrid[r][c] == MISS) printf(" O ");
            else if (shotGrid[r][c] == HIT) printf(" X ");
        }
        printf("\n");
    }
}

void TearDown(void) {
    // Free each row of both grids
    for (int i = 0; i < ROWS; i++) {
        free(shipGrid[i]);
        free(shotGrid[i]);
    }

    // Free the main grid pointers
    free(shipGrid);
    free(shotGrid);

    // Close network connections for two-player mode
    if (is_server || is_client) {
        TeardownTwoPlayer();
    }

    // Only call single-player teardown if in single-player mode
    if (!is_server && !is_client) {
        TeardownSinglePlayer();
    }
}

int letterToRow(char ch) {
    // Convert character (A-J) to row number (0-9)
    ch = toupper((unsigned char)ch);
    
    if (ch < 'A' || ch > 'J') {    // Invalid character
        return -1;
    }
    return ch - 'A';    // Convert A=0, B=1, ..., J=9
}

/* ================ SINGLE-PLAYER FUNCTIONS ================ */

void SetupSinglePlayer(void) {
    // Allocate computer grids 
    compShipGrid = malloc(ROWS * sizeof(ShipType *));
    compShotGrid = malloc(ROWS * sizeof(ShotStatus *));
    if (!compShipGrid || !compShotGrid) {
        printf("Memory allocation failed for computer grids\n");
        exit(1);
    }

    // Initialize each row of computer grids
    for (int i = 0; i < ROWS; i++) {
        compShipGrid[i] = malloc(COLS * sizeof(ShipType));
        compShotGrid[i] = malloc(COLS * sizeof(ShotStatus));
        if (!compShipGrid[i] || !compShotGrid[i]) {
            printf("Memory allocation failed for computer grids\n");
            exit(1);
        }
        // Initialize all cells to empty/default state
        for (int j = 0; j < COLS; j++) {
            compShipGrid[i][j] = NONE;
            compShotGrid[i][j] = UNTRIED;
        }
    }

    // Ships list 
    struct {
        ShipType ship;
        int length;
    } ships[] = {
        {CARRIER, 5},
        {BATTLESHIP, 4},
        {CRUISER, 3},
        {SUBMARINE, 2},
        {DESTROYER, 1}
    };
    int shipCount = sizeof(ships) / sizeof(ships[0]);

    // Place each ship randomly
    for (int i = 0; i < shipCount; i++) {
        bool placed = false;
        int attempts = 0;
        const int MAX_ATTEMPTS = 1000; // Prevent infinite loop
        
        // Keep trying to place ship until successful or max attempts reached
        while (!placed && attempts < MAX_ATTEMPTS) {
            placed = PlaceShipRandomly(compShipGrid, ships[i].ship, ships[i].length);
            attempts++;
        }
        
        // Warn if ship placement failed (should be rare with 1000 attempts)
        if (!placed) {
            printf("Warning: Failed to place %s after %d attempts\n", 
                   ships[i].ship == CARRIER ? "Carrier" :
                   ships[i].ship == BATTLESHIP ? "Battleship" :
                   ships[i].ship == CRUISER ? "Cruiser" :
                   ships[i].ship == SUBMARINE ? "Submarine" : "Destroyer", 
                   MAX_ATTEMPTS);
        }
    }
}

// Place a ship of given length on 'grid' randomly. Returns true on success.
bool PlaceShipRandomly(ShipType **grid, ShipType ship, int length) {
    int orientation = rand() % 2; // 0 = Horizontal, 1 = Vertical
    int row, col;
    int startRow, startCol, endRow, endCol;

    // Try up to 50 random positions for this ship
    for (int attempt = 0; attempt < 50; attempt++) {
        if (orientation == 0) { // Horizontal
            row = rand() % ROWS;
            col = rand() % (COLS - length + 1); // Ensure it fits horizontally
            startRow = endRow = row;
            startCol = col;
            endCol = col + length - 1;
        }
        else { // Vertical
            row = rand() % (ROWS - length + 1); // Ensure it fits vertically
            col = rand() % COLS;
            startCol = endCol = col;
            startRow = row;
            endRow = row + length - 1;
        }

        // Check if the entire placement area is empty
        bool canPlace = true;
        for (int rr = startRow; rr <= endRow; rr++) {
            for (int cc = startCol; cc <= endCol; cc++) {
                if (grid[rr][cc] != NONE) {
                    canPlace = false;
                    break;
                }
            }
            if (!canPlace) break;
        }

        // If we found a valid spot, place the ship
        if (canPlace) {
            for (int rr = startRow; rr <= endRow; rr++) {
                for (int cc = startCol; cc <= endCol; cc++) {
                    grid[rr][cc] = ship;
                }
            }
            return true;
        }
        
        // Try a different orientation
        orientation = rand() % 2;
    }
    
    return false; // Failed to place after many attempts
}

void TeardownSinglePlayer(void) {
    // Free each row of both grids
    for (int i = 0; i < ROWS; i++) {
        free(compShipGrid[i]);
        free(compShotGrid[i]);
    }

    // Free the main grid pointers
    free(compShipGrid);
    free(compShotGrid);
}

// User fires at the computer's board
ShotStatus MakeSinglePlayerShot(int row, int col) {
    // Check if hitting an already-destroyed spot (shouldn't happen with proper validation)
    if (compShipGrid[row][col] == DESTROYED) {
        return HIT;  // Consider it a hit if hitting already-hit spot
    }

    // Check if shot hits a fresh ship piece
    if (compShipGrid[row][col] != NONE) {
        compShipGrid[row][col] = DESTROYED;  // Mark ship as destroyed at this cell
        return HIT;
    }

    return MISS;  // Shot missed - no ship at target location
}

// Computer picks a random untried square to fire at user.
void GetSinglePlayerShot(int *outRow, int *outCol) {
    int r, c;
    // Find an untried cell in compShotGrid (computer's tracking)
    do {
        r = rand() % ROWS;
        c = rand() % COLS;
    } while (compShotGrid[r][c] != UNTRIED);  // Keep searching until untried cell found
    *outRow = r;
    *outCol = c;
}

// Update computer's tracking grid and user ship grid if hit.
void SinglePlayerResponse(int row, int col, ShotStatus result) {
    compShotGrid[row][col] = result;  // Update computer's shot tracking grid
    // If computer hit user's ship, mark that cell as destroyed on user's grid
    if (result == HIT && shipGrid[row][col] != DESTROYED) {
        shipGrid[row][col] = DESTROYED; 
    }
}

// Check if all ships on a grid have been destroyed
bool SinglePlayerDidWin(ShipType **grid) {
    // Scan entire grid for any remaining undestroyed ships
    for (int r = 0; r < ROWS; r++) {
        for (int c = 0; c < COLS; c++) {
            // If any cell has a ship that isn't destroyed, game continues
            if (grid[r][c] != NONE && grid[r][c] != DESTROYED) {
                return false; 
            }
        }
    }
    return true; // All ships DESTROYED
}

// Single-user loop: user then computer until someone wins 
void PlaySinglePlayer(void) {
    char input[20];

    printf("\nShip placement complete.\n");
    while (!gameOver) {
        // Get user's shot input
        int targetRow = -1, targetCol = -1;
        bool validTarget = false;

        // Keep asking for input until valid target is provided
        while (!validTarget) {
            printf("\nEnter target to fire at (e.g. A5): ");
            if (!fgets(input, sizeof(input), stdin)) {
                continue;
            }

            // Remove newline character from input
            int inputLength = strlen(input);
            if (inputLength > 0 && input[inputLength - 1] == '\n') {
                input[inputLength - 1] = '\0';
                inputLength--;
            }

            // Skip leading spaces
            int index = 0; 
            while (index < inputLength && isspace(input[index])) {
                index++;
            } 
            if (index >= inputLength) { 
                printf("Invalid input.\n"); 
                continue; 
            }

            // Validate row character (A-J)
            char rowCh = toupper(input[index]);
            if (rowCh < 'A' || rowCh >= 'A' + ROWS) { 
                printf("Invalid row (A-%c).\n", 'A' + ROWS - 1); 
                continue; 
            }

            // Remaining part should be a number (for column)
            if (index + 1 >= inputLength) {
                printf("Missing column number.\n");
                continue;
            }

            // Validate that column part contains only digits
            bool numeric = true;
            for (int i = index + 1; i < inputLength; i++) {
                if (!isdigit(input[i])) {
                    numeric = false;
                    break;
                }
            }
            if (!numeric) {
                printf("Invalid column (must be a number).\n");
                continue;
            }

            // Extract and validate column number
            targetCol = atoi(&input[index + 1]);
            if (targetCol < 0 || targetCol >= COLS) { 
                printf("Column out of range (0-%d).\n", COLS - 1); 
                continue; 
            }

            targetRow = rowCh - 'A';  // Convert row character to row index

            // Check if this cell has already been targeted
            if (shotGrid[targetRow][targetCol] != UNTRIED) {
                printf("You already fired at %c%d.\n", 'A' + targetRow, targetCol); 
                continue;
            }

            validTarget = true;  // Input is valid, exit validation loop
        }

        // Process the shot and update game state
        UpdateState(NONE, targetRow, targetCol, targetRow, targetCol);
    }
}

/* ================ TWO-PLAYER (NETWORKING) FUNCTIONS ================ */

bool InitializeTwoPlayerServer(int port) {
    is_server = true;
    my_turn = true;  // Server goes first
    
    // Create socket
    socket_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (socket_fd < 0) {
        perror("socket failed");
        return false;
    }
    
    // Set up server address
    struct sockaddr_in server_addr;
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = INADDR_ANY;
    server_addr.sin_port = htons(port);
    
    // Bind socket to specified port
    if (bind(socket_fd, (struct sockaddr*)&server_addr, sizeof(server_addr)) < 0) {
        perror("bind failed");
        return false;
    }
    
    // Start listening for incoming connections
    if (listen(socket_fd, 1) < 0) {
        perror("listen failed");
        return false;
    }
    
    printf("Server listening on port %d...\n", port);
    
    // Accept connection
    client_fd = accept(socket_fd, NULL, NULL);
    if (client_fd < 0) {
        perror("accept failed");
        return false;
    }
    
    printf("Client connected!\n");
    return true;
}

bool InitializeTwoPlayerClient(const char *ip, int port) {
    is_client = true;
    my_turn = false;  // Client goes second
    
    // Create socket
    socket_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (socket_fd < 0) {
        perror("socket failed");
        return false;
    }
    
    // Set up server address
    struct sockaddr_in server_addr;
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(port);
    
    if (inet_pton(AF_INET, ip, &server_addr.sin_addr) <= 0) {
        perror("invalid address");
        return false;
    }
    
    // Connect to server
    if (connect(socket_fd, (struct sockaddr*)&server_addr, sizeof(server_addr)) < 0) {
        perror("connection failed");
        return false;
    }
    
    printf("Connected to server at %s:%d\n", ip, port);
    return true;
}

void SetupTwoPlayer(void) {
    // Wait for other player to finish ship placement
    if (is_server) {
        printf("Waiting for client to place ships...\n");
        NetworkSendReady();    // Server signals it's ready first
        NetworkWaitForReady(); // Then waits for client ready signal
    } else {
        printf("Waiting for server to place ships...\n");
        NetworkWaitForReady(); // Client waits for server ready signal first  
        NetworkSendReady();    // Then signals it's ready
    }
    
    printf("Both players ready! Game starting...\n");
}

void PlayTwoPlayer(void) {
    char input[20];

    printf("\nStarting two-player game!\n");
    printf("You are the %s\n", is_server ? "SERVER (go first)" : "CLIENT (go second)");

    // Main game loop - continues until gameOver flag is set
    while (!gameOver) {
        if (my_turn) {
            // --- Player's turn ---
            int targetRow = -1, targetCol = -1;
            bool validTarget = false;

            // Get valid target input from player
            while (!validTarget) {
                printf("\nYour turn! Enter target (e.g. A5): ");
                if (!fgets(input, sizeof(input), stdin)) continue;

                // Parse and validate target input
                if (!GetTargetInput(input, &targetRow, &targetCol)) {
                    printf("Invalid input. Use format like A5\n");
                    continue;
                }

                // Check if target has already been fired upon
                if (shotGrid[targetRow][targetCol] != UNTRIED) {
                    printf("You already fired at %c%d.\n", 'A' + targetRow, targetCol);
                    continue;
                }

                validTarget = true;
            }

            // Send shot to opponent
            if (!NetworkSendShot(targetRow, targetCol)) {
                printf("Network error - ending game\n");
                break;
            }

            // Wait for result
            ShotStatus result;
            if (!NetworkReceiveResult(&result)) {
                printf("Network error - ending game\n");
                break;
            }

            // Check if opponent sent victory signal
            if (result == 3) {
                printf("\nAll your ships have been sunk!\nYou lose :(\n");
                gameOver = true;
                break;
            }

            // Update shot grid and display
            shotGrid[targetRow][targetCol] = result;
            printf("You fired at %c%d and %s!\n",
                   'A' + targetRow, targetCol,
                   result == HIT ? "HIT" : "MISS");
            DisplayWorld();

            // Check if player has won
            int hitCount = 0;
            for (int r = 0; r < ROWS; r++) {
                for (int c = 0; c < COLS; c++) {
                    if (shotGrid[r][c] == HIT) hitCount++;
                }
            }

            if (hitCount >= 17) {  // All ships sunk
                printf("\nCongratulations! You sank all enemy ships!\nYou win!!!\n");
                gameOver = true;
                // Send victory signal to opponent
                NetworkSendResult(3);
                break;
            }

            my_turn = false;

        } else {
            // --- Opponent's turn ---
            printf("\nWaiting for opponent to move...\n");

            // Receive shot coordinates from opponent
            char buffer[32] = {0};
            if (!NetworkReceiveData(buffer, sizeof(buffer))) {
                printf("Network error - ending game\n");
                break;
            }

            // Check for victory signal from opponent
            if (strcmp(buffer, "3") == 0) {
                printf("\nCongratulations! You sank all enemy ships!\nYou win!!!\n");
                gameOver = true;
                break;
            }

            // Parse shot coordinates
            int oppRow, oppCol;
            if (sscanf(buffer, "%d,%d", &oppRow, &oppCol) != 2) {
                printf("Invalid shot format received: %s\n", buffer);
                printf("Network error - ending game\n");
                break;
            }

            // Process opponent's shot
            ShotStatus result;
            if (shipGrid[oppRow][oppCol] != NONE && shipGrid[oppRow][oppCol] != DESTROYED) {
                result = HIT;
                shipGrid[oppRow][oppCol] = DESTROYED;
            } else {
                result = MISS;
            }

            // Send result back
            if (!NetworkSendResult(result)) {
                printf("Network error sending result\n");
                break;
            }

            printf("Opponent fired at %c%d and %s!\n",
                   'A' + oppRow, oppCol,
                   result == HIT ? "HIT" : "MISS");
            DisplayWorld();

            // Check if all my ships are destroyed
            bool allDestroyed = true;
            for (int r = 0; r < ROWS && allDestroyed; r++) {
                for (int c = 0; c < COLS && allDestroyed; c++) {
                    // If any ship cell is not destroyed, game continues
                    if (shipGrid[r][c] != NONE && shipGrid[r][c] != DESTROYED) {
                        allDestroyed = false;
                    }
                }
            }

            // If all ships destroyed, player loses
            if (allDestroyed) {
                printf("\nAll your ships have been sunk!\nYou lose :(\n");
                gameOver = true;
                // Send victory signal to opponent
                NetworkSendResult(3);
                break;
            }

            my_turn = true;  // Opponent's turn ends, player's turn begins
        }
    }
}


bool NetworkSendShot(int row, int col) {
    char buffer[32];
    // Format coordinates as "row,col" string
    snprintf(buffer, sizeof(buffer), "%d,%d", row, col);
    int len = strlen(buffer);
    
    // Send data to opponent - server sends to client, client sends to server socket
    if (send(is_server ? client_fd : socket_fd, buffer, len, 0) != len) {
        perror("send failed");
        return false;
    }
    return true;
}

bool NetworkReceiveData(char *buffer, int bufferSize) {
    // Receive data from opponent - null-terminate the received data
    if (recv(is_server ? client_fd : socket_fd, buffer, bufferSize-1, 0) <= 0) {
        perror("recv failed");
        return false;
    }
    return true;
}

bool NetworkSendResult(ShotStatus result) {
    char buffer[32];
    // Convert result to string (0=MISS, 1=HIT, 3=victory signal)
    snprintf(buffer, sizeof(buffer), "%d", result);
    
    // Send result to opponent
    if (send(is_server ? client_fd : socket_fd, buffer, strlen(buffer), 0) <= 0) {
        perror("send result failed");
        return false;
    }
    return true;
}

bool NetworkReceiveResult(ShotStatus *result) {
    char buffer[32] = {0};
    
    // Receive result from opponent
    if (recv(is_server ? client_fd : socket_fd, buffer, sizeof(buffer)-1, 0) <= 0) {
        perror("recv result failed");
        return false;
    }
    
    *result = atoi(buffer);  // Convert string back to integer and store in result
    return true;
}

// Send ready signal to opponent
void NetworkSendReady(void) {
    const char *ready_msg = "READY";
    send(is_server ? client_fd : socket_fd, ready_msg, strlen(ready_msg), 0);
}

// Wait for ready signal from opponent
void NetworkWaitForReady(void) {
    char buffer[32] = {0};
    recv(is_server ? client_fd : socket_fd, buffer, sizeof(buffer)-1, 0);
}

void TeardownTwoPlayer(void) {
    // Close network connections
    if (client_fd != -1) {
        close(client_fd);
        client_fd = -1;
    }
    if (socket_fd != -1) {
        close(socket_fd);
        socket_fd = -1;
    }
}

bool GetTargetInput(const char *input, int *row, int *col) {
    char temp[20];
    // Copy input to temporary buffer for processing
    strncpy(temp, input, sizeof(temp)-1);
    temp[sizeof(temp)-1] = '\0';
    
    // Remove newline
    int len = strlen(temp);
    if (len > 0 && temp[len-1] == '\n') {
        temp[len-1] = '\0';
        len--;
    }
    
    // Skip spaces
    int index = 0;
    while (index < len && isspace(temp[index])) index++;
    if (index >= len) return false;
    
    // Validate row character (A-J)
    char rowCh = toupper(temp[index]);
    if (rowCh < 'A' || rowCh >= 'A' + ROWS) return false;
    
    if (index + 1 >= len) return false;  // Ensure column number is present
    
    // Validate that remaining characters are digits
    for (int i = index + 1; i < len; i++) {
        if (!isdigit(temp[i])) return false;
    }
    
    // Extract and validate column number
    *col = atoi(&temp[index + 1]);
    if (*col < 0 || *col >= COLS) return false;
    
    // Convert row character to row index
    *row = rowCh - 'A';
    return true;
}