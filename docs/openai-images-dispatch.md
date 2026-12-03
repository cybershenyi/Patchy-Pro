# Studio multi-model dispatch

For Create, Edit and Remove, Send to models chooses configured providers and an output count per model. The dialog shows the destination and uses the corresponding provider key. The reference row above the shared prompt accepts files and clipboard images. All checked cards receive the same numbered reference images. Removal with references uses an outlined edit instead of a separate mask. Deal submits the checked cards in parallel. The same window shows the shared prompt, reference thumbnail, elapsed time and each model’s results. Each edit or removal card has its own surrounding-pixel range. Each model has a card with its status and previews. Click a thumbnail to enlarge it, or reopen the window from the tools panel. Results are written on separate model-named layers. Remove starts at one variation, and Edit remembers its last count. Stop cancels the outstanding requests.

The model picker opens next to the dispatch button. The selection toolbar also accepts text, shape, group and adjustment layers by sampling the visible composite.

In the AI Image Tools panel, Edit and Remove keep a selection task for each submission. Draw the next selection and submit while an earlier one is running. Click a task below the submit button to restore its canvas selection and inspect saved prompts and returned images inline. Its context menu removes the task and its generated layers. Resubmit sends the revised prompt with the saved input pixels, mask, references, model and count. Each attempt keeps its results. Stop in the task details cancels the selected attempt.

Task history lasts while its document is open. When another document is in front, a finished selection edit waits until its own document is active to place the result. Revisions and results targeting a layer that has since changed go on a new layer.

AI image submissions, including retries and descriptions, wait three seconds by default. Application preferences can turn the countdown off or set it to two through five seconds. Each model card and the dealer footer can cancel pending work. Cancelling during the countdown sends nothing. After dispatch, cancellation stops local work and the provider may already have processed the request.

The dealer shows one to four outputs per model as numbered buttons. Medium and large context add a uniform border whose area is approximately 20% or 50% of the selection bounding box, clipped at the document boundary. The card shows the effective crop dimensions. Extra large uses the entire canvas. The shared prompt accommodates multiline composition and hides its placeholder during IME preedit.

## Selection expansion and task times

Edit and Remove can expand the editable coverage before computing the input crop and the return mask. None uses the original mask. Small (default) grows by 5% of the shorter side, clamped to 2 through 8 pixels per side. Large uses 10%, clamped to 4 through 16 pixels. Surrounding context is measured separately from the expanded bounds. History keeps the original canvas selection and the expansion of each submission. Completed task summaries show the local date and time of the first outbound request after any send delay. Remembered OpenAI and Seedream keys are saved when the field is edited.

OpenAI unit prices and task estimates show USD and approximate CNY using the displayed dated USD/CNY central parity. A USD range converts both endpoints before rounding. Unknown costs retain the provider-bill message.

The Result Layer Settings foldout in Config stores the Smart Object, Gaussian Blur and Unsharp Mask choices. All switches start off. Enabling either filter requires an embedded Smart Object. Image requests capture the treatment at submission. Results store their original pixels in the embedded PSB and use an editable filter stack, first Gaussian Blur, then Unsharp Mask. A single unfiltered choice can remain a plain layer, while multiple alternatives share the existing editable result object.
