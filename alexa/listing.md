# robo buddy: alexa skill store listing

Paste these into the Distribution tab of the skill at developer.amazon.com/alexa.

**Public name:** Robo Buddy

**One sentence description:**
Chat with Robo, a chill little robot buddy who answers anything in his own voice.

**Detailed description:**
Robo is a friendly little robot you can just talk to. Ask him a question, get a joke, tell him about your day, or ask what's going on in the world. He answers in a sentence or two, in his own voice, and remembers what you just said so follow-ups work. Say "bye" when you're done.

Robo also lives on the web at robo.damonite.com, and on phones, Windows, Discord and a bunch of game consoles.

He has a daily chat limit shared by everyone. If it runs out, he takes a nap and is back the next day.

**What's new:** First release.

**Example phrases** (each one has to work exactly as written):
1. Alexa, open robo buddy
2. Alexa, ask robo buddy to tell me a joke
3. Alexa, ask robo buddy what's the capital of Australia

**Small icon:** icon-108.png
**Large icon:** icon-512.png
**Category:** Novelty & Humor
**Keywords:** robo, robot, chat, buddy, friend, jokes, talk, questions
**Privacy policy URL:** https://robo.damonite.com/privacy
**Terms of use URL:** (leave empty)

## Privacy & compliance answers
- Does this skill allow users to make purchases or spend real money? **No**
- Does this skill collect users' personal information? **No**
- Is this skill directed to or does it target children under the age of 13? **No**
- Does this skill contain advertising? **No**
- Export compliance: **check it**

## Testing instructions (for Amazon's reviewers)
Robo Buddy is an open-ended chat skill. Every utterance goes to the TalkIntent catch-all slot and is answered by a small AI model on our server (Cloudflare Workers AI), in one or two short sentences. Answers play as MP3 audio of Robo's own voice; if his voice isn't ready in time, Alexa's voice reads the answer instead. The session stays open for follow-ups ("Anything else?"), and "bye", "stop" or "cancel" end it. There is a daily usage limit; when it is reached Robo says he's out of juice for today and ends the session. No account linking or permissions are needed (the time zone comes from the Alexa settings API).

## Other countries
The model is written for English (US). For the UK, Canada, Australia and India stores, add those English languages in the skill (top-left language menu) and paste the same `model.json` into each one's JSON Editor.

## Availability
Where would you like this skill to be available? **All countries and regions where Amazon distributes skills** (it only speaks English, so English-language stores).
