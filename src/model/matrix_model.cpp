#include "matrix_model.h"

void matrix_model_init(matrix_model_t *model)
{
    if (!model) {
        return;
    }

    model->reserved = 0;
}
