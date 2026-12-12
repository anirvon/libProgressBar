#include "ProgressBar.h"

// Include the library from a second source file to detect duplicate definitions.
void processBatch()
{
    progress::ProgressBar bar(2);
    bar.advance();
    bar.advance();
}
