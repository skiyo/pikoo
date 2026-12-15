# Explore Pikoo with a child

**English** | [简体中文](agent.zh-CN.md) · [Documentation](README.md)

Choose a short activity with a result you can see or hear. An adult sets up the board and decides which services can receive audio, text and images. Start with [privacy controls](../SECURITY.md) and [installation](getting-started.md).

## Fly it twice

1. Give two planes different names. Ask how bending one wing might change a flight. Try one change and tell Pikoo what happened. Ask it to summarize what you tried. Let the reply finish.
2. Ask “What did we change on Swift?” after a break. A useful note might mention the left wing and a shorter flight. [Automatic memory](context-memory.md) is selective. If an important detail is missing, ask to save it explicitly.
3. Ask for a written flight log. On a configured Audio Board check the [library](files.md) for the complete text. On either voice board ask about your conclusion. These two results have independent checks.

## Read a word together

On [Audio Board](audio-board.md), fit the OV5640 and the rear touch display. Configure Live and an image-capable Responses model. Use a card with one word, such as “orbit”.

1. Start a conversation. Point the camera at the card and ask “Read this word.” Wait for the whole picture to appear.
2. Check the entire picture together. Retake it if anything private is visible. To finish without sending, cancel the review.
3. Wait 600 ms after the full image appears. Make a new K1 press or tap the check mark to send this image.
4. Keep chatting while you wait. Try “How does the moon move?” Once Pikoo has read the word, ask “Can you use it in a sentence?”

The red mic means voice upload is still active. Hold K2 to end the call and keep the screen open. A result can arrive as text even when speech is unavailable. [Check the two paths](parallel-vision.md) · [Retake or discard](camera.md)

## Make a face, then change the rules

On [DualEye](dualeye.md), wake the device and wait for the greeting. Ask “Blink left”, then “Look right”. Take turns describing what changed. Try “Don't blink”. The agent should reject the gesture, though natural idle animation can continue. The two screens draw eyes and cannot see the child.

If the gesture does not match, compare the [supported actions](capabilities.md) with the [DualEye snapshots](dualeye.md#run-the-preview). Network speech recognition and tool selection can make mistakes.

## Plan a paper rocket

Ask “Add cardboard to my shopping list.” Read the list back. Then say “Remember that Lin likes planets.” After a restart, ask “What does Lin like?” A [list item and a memory](context-memory.md) are stored separately. Remove each test item when finished.

Use invented names. Everyone using this device shares the same records. A parent can inspect records through [USB](usage.md#try-the-local-tools) without calling a model. For an online follow-up, ask “How many moons does Mars have?” and check the source together if [Search](configuration.md) is enabled.

## What's available offline?

The voice boards can detect the wake phrase locally. All boards can manage memory directly over USB. Conversation and model reasoning use the services the adult configures, which may charge for use. There is no speaker identification, cross-device memory sync, built-in alarm clock or general smart-home controller. [Choose a board](hardware-profiles.md) · [Meet the plugins](../firmware/plugins/README.md)
