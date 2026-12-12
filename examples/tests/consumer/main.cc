#include "ProgressBar.h"

void processBatch();

int main()
{
    progress::Options options;
    options.enabled = false;
    progress::ProgressBar bar(1, options);
    processBatch();
    bar.advance();
}
